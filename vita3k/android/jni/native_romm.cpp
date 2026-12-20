// Vita3K emulator project
// Copyright (C) 2026 Vita3K team
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

// Streams games from RomM: the library opens a game here before it starts, and the launch mounts its files.

#include "android_state.h"
#include "romm.h"

#include <RomMEngine.h>

#include <compat/functions.h>
#include <config/settings.h>
#include <content/title.h>
#include <io/state.h>
#include <packages/license.h>
#include <packages/sfo.h>
#include <util/log.h>

#include <algorithm>
#include <cstring>

namespace {

constexpr size_t LICENSE_SIZE = 512;
constexpr size_t LICENSE_CONTENT_ID = 0x10;
constexpr size_t CONTENT_ID_SIZE = 36;

class StreamedFile : public content::File {
public:
    explicit StreamedFile(std::unique_ptr<RomM::OpenFile> file)
        : file(std::move(file)) {
    }

    uint64_t size() const override {
        return file->Size();
    }

    size_t read(uint64_t offset, void *data, size_t length) override {
        return file->Read(offset, static_cast<uint8_t *>(data), length);
    }

private:
    const std::unique_ptr<RomM::OpenFile> file;
};

content::FilePtr open_streamed(const std::string &path) {
    auto file = RomM::OpenFile::Open(path);
    return file ? std::make_shared<StreamedFile>(std::move(file)) : nullptr;
}

struct Game {
    std::string path; // in RomM
    app::AppEntry entry;
    std::shared_ptr<const content::Tree> app;
    std::shared_ptr<const content::Tree> addcont;
};

std::mutex s_mutex;
std::optional<Game> s_opened;
std::optional<Game> s_selected;

std::vector<std::string> string_array(JNIEnv *env, jobjectArray array) {
    std::vector<std::string> strings;
    for (jsize i = 0; i < env->GetArrayLength(array); ++i) {
        auto *string = static_cast<jstring>(env->GetObjectArrayElement(array, i));
        strings.push_back(jstring_to_string(env, string));
        env->DeleteLocalRef(string);
    }
    return strings;
}

fs::path license_path(const EmuEnvState &emuenv, const std::string &content_id) {
    // PCSE00001 in UP0000-PCSE00001_00-0000000000000000
    const auto title_id = content_id.size() == CONTENT_ID_SIZE ? content_id.substr(7, 9) : "";
    return emuenv.vita_fs_path / "ux0/license" / title_id / (content_id + ".rif");
}

std::vector<uint8_t> read_license(const fs::path &path) {
    std::vector<uint8_t> license(LICENSE_SIZE);
    fs::ifstream file(path, std::ios::binary);
    if (!file.read(reinterpret_cast<char *>(license.data()), license.size()))
        license.clear();
    return license;
}

// The licenses that are files of their own in RomM, by content ID
std::map<std::string, std::vector<uint8_t>> read_licenses(const std::vector<std::string> &paths) {
    std::map<std::string, std::vector<uint8_t>> licenses;
    for (const auto &path : paths) {
        const auto file = open_streamed(path);
        auto license = file && file->size() == LICENSE_SIZE ? content::read_all(*file) : std::nullopt;
        if (!license)
            continue;
        const auto *content_id = reinterpret_cast<const char *>(license->data() + LICENSE_CONTENT_ID);
        licenses[std::string(content_id, strnlen(content_id, CONTENT_ID_SIZE))] = std::move(*license);
    }
    return licenses;
}

// The app reads its own license from there.
void store_license(const EmuEnvState &emuenv, const content::Title &title) {
    if (title.license.empty())
        return;
    const auto path = license_path(emuenv, title.info.content_id);
    if (read_license(path) == title.license)
        return;
    fs::create_directories(path.parent_path());
    fs::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char *>(title.license.data()), title.license.size());
}

app::AppEntry entry_of(const sfo::SfoAppInfo &info) {
    app::AppEntry entry;
    entry.app_ver = info.app_version;
    entry.category = info.app_category;
    entry.content_id = info.app_content_id;
    entry.addcont = info.app_addcont;
    entry.savedata = info.app_savedata;
    entry.parental_level = info.app_parental_level;
    entry.stitle = info.app_short_title;
    entry.title = info.app_title;
    entry.title_id = info.app_title_id;
    entry.path = info.app_title_id;
    return entry;
}

} // namespace

namespace romm {

void mount_selected(EmuEnvState &emuenv, const std::string &app_path) {
    const std::lock_guard<std::mutex> lock(s_mutex);
    auto &apps_list = emuenv.app.apps_list;
    const std::lock_guard<std::mutex> list_lock(apps_list.mutex);
    emuenv.io.mounts.clear();
    apps_list.mounted.reset();
    emuenv.frame_listener = nullptr;
    if (!s_selected || s_selected->entry.path != app_path)
        return;

    LOG_INFO("{} is streamed from RomM", app_path);
    apps_list.mounted = s_selected->entry;
    emuenv.license.rif.erase(s_selected->entry.title_id); // a license may have been added since it was looked for
    emuenv.io.mounts.set("app/" + app_path, s_selected->app);
    if (!s_selected->addcont->empty())
        emuenv.io.mounts.set("addcont/" + s_selected->entry.addcont, s_selected->addcont);
    emuenv.frame_listener = RomM::FrameShown;
}

void quit_game() {
    RomM::QuitGame();
}

} // namespace romm

extern "C" {

// Opens the game in the first file, with the updates and add-ons in the others. It is kept for selectGame.
JNIEXPORT jobject JNICALL
Java_org_vita3k_emulator_romm_NativeRomM_openGame(JNIEnv *env, jclass, jobjectArray path_array, jobjectArray license_array) {
    auto *emuenv = get_emuenv();
    const auto paths = string_array(env, path_array);
    if (!emuenv || paths.empty())
        return nullptr;

    std::vector<content::FilePtr> files;
    for (const auto &path : paths) {
        if (auto file = open_streamed(path))
            files.push_back(std::move(file));
        else if (files.empty())
            return nullptr;
        else
            LOG_WARN("Cannot open an update or add-on in RomM: {}", path);
    }
    const auto licenses = read_licenses(string_array(env, license_array));

    std::map<std::pair<std::string, std::string>, sfo::SfoAppInfo> infos; // by title ID and version
    const auto read_info = [&](const std::vector<uint8_t> &param_sfo) -> std::optional<content::Info> {
        sfo::SfoAppInfo info;
        if (!sfo::get_param_info(info, param_sfo, emuenv->cfg.sys_lang))
            return std::nullopt;
        infos[{ info.app_title_id, info.app_version }] = info;
        return content::Info{ info.app_title_id, info.app_content_id, info.app_category, info.app_version, info.app_addcont };
    };
    const auto find_licenses = [&](const std::string &content_id) {
        std::vector<std::vector<uint8_t>> found{ read_license(license_path(*emuenv, content_id)) };
        if (const auto known = licenses.find(content_id); known != licenses.end())
            found.push_back(known->second);
        return found;
    };
    const auto scratch = emuenv->cache_path / "romm-open";
    fs::remove_all(scratch);
    fs::create_directories(scratch);
    auto title = content::open_title(files, read_info, find_licenses, scratch.string());
    fs::remove_all(scratch);
    if (title.error != content::TitleError::none)
        LOG_ERROR("Cannot open {}: error {}, {}", paths.front(), static_cast<int>(title.error), title.details);
    else if (!title.details.empty())
        LOG_WARN("{} starts without {}", paths.front(), title.details);

    const auto entry = entry_of(infos[{ title.info.title_id, title.info.version }]);
    if (title.error == content::TitleError::none) {
        store_license(*emuenv, title);
        const std::lock_guard<std::mutex> lock(s_mutex);
        s_opened = Game{ paths.front(), entry, std::make_shared<content::Tree>(std::move(title.app)), std::make_shared<content::Tree>(std::move(title.addcont)) };
    }

    jclass game_class = env->FindClass("org/vita3k/emulator/romm/NativeRomM$Game");
    jmethodID constructor = env->GetMethodID(game_class, "<init>", "(ILjava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
    const auto string = [env](const std::string &value) { return env->NewStringUTF(value.c_str()); };
    return env->NewObject(game_class, constructor, static_cast<jint>(title.error), string(title.details),
        string(entry.title_id), string(entry.title), string(entry.category), string(entry.app_ver), string(entry.savedata));
}

// The next launch streams the game that was opened last, if it is the one at this path. With null it streams none.
JNIEXPORT jboolean JNICALL
Java_org_vita3k_emulator_romm_NativeRomM_selectGame(JNIEnv *env, jclass, jstring path) {
    const std::lock_guard<std::mutex> lock(s_mutex);
    if (path && s_opened && s_opened->path == jstring_to_string(env, path))
        s_selected = std::move(s_opened);
    else
        s_selected.reset();
    s_opened.reset();
    return s_selected ? JNI_TRUE : JNI_FALSE;
}

// What the app list shows about a title: whether it has its own settings, its compatibility, when it was last played
// and for how long
JNIEXPORT jlongArray JNICALL
Java_org_vita3k_emulator_romm_NativeRomM_titleState(JNIEnv *env, jclass, jstring title_id_str) {
    jlong state[4] = { 0, static_cast<jlong>(CompatibilityState::UNKNOWN), 0, 0 };
    if (const auto *emuenv = get_emuenv()) {
        const auto title_id = jstring_to_string(env, title_id_str);
        state[0] = config::has_custom_config(emuenv->config_path, title_id);
        state[1] = static_cast<jlong>(compat::get_app_compat(emuenv->compat, title_id));
        const auto times = app::get_user_app_times(*emuenv);
        if (const auto time = times.find(title_id); time != times.end()) {
            state[2] = static_cast<jlong>(time->second.last_time_used);
            state[3] = static_cast<jlong>(time->second.time_used);
        }
    }
    jlongArray result = env->NewLongArray(4);
    env->SetLongArrayRegion(result, 0, 4, state);
    return result;
}

// The name and the save folder of an installed app
JNIEXPORT jobjectArray JNICALL
Java_org_vita3k_emulator_romm_NativeRomM_installedApp(JNIEnv *env, jclass, jstring title_id) {
    const auto app = find_app_by_title_id(jstring_to_string(env, title_id));
    if (!app)
        return nullptr;
    jobjectArray result = env->NewObjectArray(2, env->FindClass("java/lang/String"), nullptr);
    env->SetObjectArrayElement(result, 0, env->NewStringUTF(app->title.c_str()));
    env->SetObjectArrayElement(result, 1, env->NewStringUTF(app->savedata.c_str()));
    return result;
}

// The folder with the saves of the active user
JNIEXPORT jstring JNICALL
Java_org_vita3k_emulator_romm_NativeRomM_saveFolder(JNIEnv *env, jclass) {
    const auto *emuenv = get_emuenv();
    if (!emuenv)
        return nullptr;
    return env->NewStringUTF((emuenv->vita_fs_path / "ux0/user" / emuenv->io.user_id / "savedata").c_str());
}

} // extern "C"
