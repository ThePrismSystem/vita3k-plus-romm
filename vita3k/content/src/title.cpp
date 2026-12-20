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

#include <content/title.h>

#include <content/pfs.h>
#include <content/pkg.h>
#include <content/zip.h>

#include <algorithm>
#include <cstring>
#include <iterator>

namespace content {

namespace {

using Bytes = std::vector<uint8_t>;

constexpr auto PARAM_SFO = "sce_sys/param.sfo";
constexpr auto WORK_BIN = "sce_sys/package/work.bin";
constexpr size_t LICENSE_SIZE = 512;
constexpr size_t LICENSE_ID_OFFSET = 0x10;
constexpr size_t LICENSE_ID_SIZE = 0x30;
constexpr size_t LICENSE_KEY_OFFSET = 0x50;
// "UP0000-PCSE00001_00-" comes before the name of an add-on's folder
constexpr size_t CONTENT_ID_PREFIX = 20;

// A game, update or add-on
struct Part {
    Info info;
    Tree files;

    bool is_update() const { return info.category.starts_with("gp"); }
    bool is_add_on() const { return info.category == "ac"; }
};

using Licenses = std::map<std::string, Bytes>; // by content ID

Bytes read_file(const Tree &tree, std::string_view path) {
    const auto file = tree.open(path);
    return file ? read_all(*file).value_or(Bytes()) : Bytes();
}

void add_parts(const FilePtr &file, const ReadInfo &read_info, std::vector<Part> &parts, Licenses &licenses) {
    if (auto package = read_pkg(file)) {
        if (auto info = read_info(package->param_sfo))
            parts.push_back({ std::move(*info), std::move(package->files) });
        return;
    }
    const auto archive = read_zip(file);
    if (!archive)
        return;

    std::vector<std::string> folders;
    for (const auto &[key, entry] : archive->entries()) {
        if (key == PARAM_SFO || key.ends_with(std::string("/") + PARAM_SFO))
            folders.push_back(key.substr(0, key.size() - std::strlen(PARAM_SFO)));
        if (entry.size == LICENSE_SIZE && (key.ends_with(".rif") || key.ends_with("work.bin"))) {
            auto license = read_file(*archive, entry.path);
            if (license.size() != LICENSE_SIZE)
                continue;
            const auto *id = reinterpret_cast<const char *>(license.data()) + LICENSE_ID_OFFSET;
            licenses.try_emplace(std::string(id, strnlen(id, LICENSE_ID_SIZE)), std::move(license));
        }
    }
    for (const auto &folder : folders) {
        const bool is_inside_another = std::ranges::any_of(folders, [&](const auto &other) { return other != folder && folder.starts_with(other); });
        if (is_inside_another)
            continue;
        auto files = archive->below(folder);
        if (auto info = read_info(read_file(files, PARAM_SFO)))
            parts.push_back({ std::move(*info), std::move(files) });
    }
}

std::string reason(TitleError error, const std::string &details) {
    switch (error) {
    case TitleError::missing_license: return "no license";
    case TitleError::wrong_license: return "wrong license";
    default: return details;
    }
}

bool is_folder_name(std::string_view name) {
    return !name.empty() && !name.starts_with('.') && name.find_first_of("/\\:") == std::string_view::npos;
}

class Opener {
public:
    Opener(Licenses licenses, const FindLicenses &find_licenses, const std::filesystem::path &scratch)
        : licenses(std::move(licenses))
        , find_licenses(find_licenses)
        , scratch(scratch) {
    }

    // Decrypts the part if it is encrypted, with the spare license if its own don't fit. Returns the one it used.
    TitleError open(Part &part, Bytes &license, std::string &details) {
        auto candidates = licenses_for(part);
        if (!license.empty())
            candidates.push_back(license);
        if (!is_encrypted(part.files)) {
            license = candidates.empty() ? Bytes() : candidates.front();
            return TitleError::none;
        }
        for (auto &candidate : candidates) {
            Klicensee key;
            std::memcpy(key.data(), candidate.data() + LICENSE_KEY_OFFSET, key.size());
            auto decrypted = decrypt_folder(part.files, key, scratch);
            if (decrypted.error == PfsError::wrong_license)
                continue;
            details = decrypted.details;
            if (decrypted.error == PfsError::damaged)
                return TitleError::damaged;
            part.files = std::move(decrypted.files);
            license = std::move(candidate);
            return TitleError::none;
        }
        details = part.info.content_id;
        return candidates.empty() ? TitleError::missing_license : TitleError::wrong_license;
    }

private:
    std::vector<Bytes> licenses_for(const Part &part) const {
        std::vector<Bytes> found{ read_file(part.files, WORK_BIN) };
        if (const auto known = licenses.find(part.info.content_id); known != licenses.end())
            found.push_back(known->second);
        std::ranges::move(find_licenses(part.info.content_id), std::back_inserter(found));
        std::erase_if(found, [](const Bytes &license) { return license.size() != LICENSE_SIZE; });
        return found;
    }

    const Licenses licenses;
    const FindLicenses &find_licenses;
    const std::filesystem::path &scratch;
};

} // namespace

Title open_title(const std::vector<FilePtr> &files, const ReadInfo &read_info, const FindLicenses &find_licenses, const std::filesystem::path &scratch) {
    std::vector<Part> parts;
    Licenses licenses;
    for (const auto &file : files)
        add_parts(file, read_info, parts, licenses);

    Title title;
    const auto app = std::ranges::find_if(parts, [](const Part &part) { return !part.is_update() && !part.is_add_on(); });
    if (app == parts.end()) {
        title.error = TitleError::no_game;
        return title;
    }
    Opener opener(std::move(licenses), find_licenses, scratch);
    title.error = opener.open(*app, title.license, title.details);
    title.info = app->info;
    if (title.error != TitleError::none)
        return title;
    title.app = std::move(app->files);

    std::string left_out;
    const auto leave_out = [&](const Part &part, const std::string &reason) {
        left_out += (left_out.empty() ? "" : ", ") + part.info.content_id + " (" + reason + ")";
    };

    // Every update has all the changes of those before it.
    Part *update = nullptr;
    for (auto &part : parts) {
        if (part.is_update() && part.info.title_id == title.info.title_id && (!update || part.info.version > update->info.version))
            update = &part;
    }
    if (update) {
        auto license = title.license;
        const auto error = opener.open(*update, license, title.details);
        if (error == TitleError::none) {
            title.app.add("", update->files);
            title.info.version = update->info.version;
        } else {
            leave_out(*update, reason(error, title.details));
        }
    }

    for (auto &part : parts) {
        if (!part.is_add_on() || part.info.title_id != title.info.addcont || part.info.content_id.size() <= CONTENT_ID_PREFIX)
            continue;
        const auto name = part.info.content_id.substr(CONTENT_ID_PREFIX);
        if (!is_folder_name(name))
            continue;
        Bytes license;
        const auto error = opener.open(part, license, title.details);
        if (error == TitleError::none)
            title.addcont.add(name, part.files);
        else
            leave_out(part, reason(error, title.details));
    }
    title.details = std::move(left_out);
    return title;
}

} // namespace content
