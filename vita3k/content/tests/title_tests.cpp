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

#include "pfs_writer.h"
#include "pkg_writer.h"
#include "test_files.h"

#include <content/title.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <sstream>

using namespace content;
using namespace test;

namespace {

using Bytes = std::vector<uint8_t>;
using Files = std::vector<std::pair<std::string, Bytes>>;
using Licenses = std::vector<Bytes>;

constexpr Klicensee GAME_KEY = { 1, 2, 3, 4, 5 };
constexpr Klicensee ADD_ON_KEY = { 5, 4, 3, 2, 1 };
constexpr auto GAME_ID = "UP0000-PCSE00001_00-GAME000000000000";
constexpr auto ADD_ON_ID = "UP0000-PCSE00001_00-ADDON00000000001";

Bytes text(const std::string &value) {
    return { value.begin(), value.end() };
}

std::string string(const Bytes &bytes) {
    return { bytes.begin(), bytes.end() };
}

// Stands in for a real param.sfo
Bytes sfo(const std::string &category, const std::string &version = "01.00", const std::string &content_id = GAME_ID, const std::string &title_id = "PCSE00001") {
    return text(title_id + "|" + content_id + "|" + category + "|" + version);
}

std::optional<Info> read_info(const Bytes &data) {
    std::istringstream stream(string(data));
    Info info;
    if (!std::getline(stream, info.title_id, '|') || !std::getline(stream, info.content_id, '|') || !std::getline(stream, info.category, '|') || !std::getline(stream, info.version))
        return std::nullopt;
    info.addcont = info.title_id;
    return info;
}

Bytes license(const std::string &content_id, const Klicensee &key) {
    Bytes result(512);
    std::ranges::copy(content_id, result.begin() + 0x10);
    std::ranges::copy(key, result.begin() + 0x50);
    return result;
}

Licenses no_licenses(const std::string &) {
    return {};
}

FilePtr archive(const Files &files) {
    return std::make_shared<MemoryFile>(make_zip(files));
}

// Adds an encrypted folder to an archive
void add(Files &files, const std::string &path, const Tree &folder) {
    for (const auto &[key, entry] : folder.entries()) {
        if (!entry.is_directory)
            files.emplace_back(path + entry.path, bytes_of(folder, entry.path));
    }
}

Tree encrypted(const Bytes &param_sfo, const std::string &file, const std::string &data, const Klicensee &key) {
    return make_encrypted_folder({ { "sce_sys/param.sfo", param_sfo, false }, { file, text(data) } }, key);
}

Title open(const std::vector<FilePtr> &files, const FindLicenses &find_licenses = no_licenses) {
    const TemporaryFolder scratch;
    return open_title(files, read_info, find_licenses, scratch.path);
}

} // namespace

TEST(Titles, AHomebrewGame) {
    const auto title = open({ archive({ { "eboot.bin", text("game") }, { "sce_sys/param.sfo", sfo("gd") } }) });
    ASSERT_EQ(title.error, TitleError::none) << title.details;
    EXPECT_EQ(title.info.title_id, "PCSE00001");
    EXPECT_EQ(string(bytes_of(title.app, "eboot.bin")), "game");
    EXPECT_TRUE(title.license.empty());
    EXPECT_TRUE(title.addcont.empty());
}

TEST(Titles, AGameInAFolder) {
    const auto title = open({ archive({ { "app/PCSE00001/eboot.bin", text("game") }, { "app/PCSE00001/sce_sys/param.sfo", sfo("gd") }, { "app/PCSE00001/a/sce_sys/param.sfo", sfo("gd", "01.00", "other", "OTHER0000") } }) });
    ASSERT_EQ(title.error, TitleError::none) << title.details;
    EXPECT_EQ(title.info.title_id, "PCSE00001");
    EXPECT_EQ(string(bytes_of(title.app, "eboot.bin")), "game");
}

TEST(Titles, OtherFilesAreNoGame) {
    EXPECT_EQ(open({ std::make_shared<MemoryFile>(random_bytes(1000, 1)) }).error, TitleError::no_game);
    EXPECT_EQ(open({ archive({ { "readme.txt", text("hello") } }) }).error, TitleError::no_game);
    EXPECT_EQ(open({ archive({ { "sce_sys/param.sfo", sfo("gp") } }) }).error, TitleError::no_game);
    EXPECT_EQ(open({}).error, TitleError::no_game);
}

TEST(Titles, AnEncryptedGameWithItsLicense) {
    const auto work_bin = license(GAME_ID, GAME_KEY);
    Files files{ { "PCSE00001/sce_sys/package/work.bin", work_bin } };
    add(files, "PCSE00001/", encrypted(sfo("gd"), "eboot.bin", "game", GAME_KEY));
    const auto title = open({ archive(files) });
    ASSERT_EQ(title.error, TitleError::none) << title.details;
    EXPECT_EQ(string(bytes_of(title.app, "eboot.bin")), "game");
    EXPECT_EQ(title.license, work_bin);
}

TEST(Titles, ALicenseFromElsewhere) {
    Files files;
    add(files, "", encrypted(sfo("gd"), "eboot.bin", "game", GAME_KEY));
    const auto missing = open({ archive(files) });
    EXPECT_EQ(missing.error, TitleError::missing_license);
    EXPECT_EQ(missing.details, GAME_ID);

    const auto title = open({ archive(files) }, [](const std::string &id) { return id == GAME_ID ? Licenses{ license(id, GAME_KEY) } : Licenses(); });
    ASSERT_EQ(title.error, TitleError::none) << title.details;
    EXPECT_EQ(string(bytes_of(title.app, "eboot.bin")), "game");
    EXPECT_EQ(title.license, license(GAME_ID, GAME_KEY));

    const auto wrong = open({ archive(files) }, [](const std::string &id) { return Licenses{ license(id, ADD_ON_KEY) }; });
    EXPECT_EQ(wrong.error, TitleError::wrong_license);
    EXPECT_EQ(wrong.details, GAME_ID);
}

TEST(Titles, TriesEveryLicense) {
    Files files{ { "sce_sys/package/work.bin", license(GAME_ID, ADD_ON_KEY) } };
    add(files, "", encrypted(sfo("gd"), "eboot.bin", "game", GAME_KEY));
    const auto title = open({ archive(files) }, [](const std::string &id) { return Licenses{ license(id, { 9 }), license(id, GAME_KEY) }; });
    ASSERT_EQ(title.error, TitleError::none) << title.details;
    EXPECT_EQ(string(bytes_of(title.app, "eboot.bin")), "game");
    EXPECT_EQ(title.license, license(GAME_ID, GAME_KEY));
}

TEST(Titles, ADumpWithEverythingInOneArchive) {
    Files files{
        { "license/app/PCSE00001/1.rif", license(GAME_ID, GAME_KEY) },
        { "license/addcont/PCSE00001/ADDON/2.rif", license(ADD_ON_ID, ADD_ON_KEY) },
    };
    add(files, "app/PCSE00001/", encrypted(sfo("gd"), "eboot.bin", "old", GAME_KEY));
    add(files, "patch/PCSE00001/", encrypted(sfo("gp", "01.02"), "eboot.bin", "new", GAME_KEY));
    add(files, "addcont/PCSE00001/ADDON00000000001/", encrypted(sfo("ac", "01.00", ADD_ON_ID), "level", "more", ADD_ON_KEY));
    const auto title = open({ archive(files) });
    ASSERT_EQ(title.error, TitleError::none) << title.details;
    EXPECT_EQ(string(bytes_of(title.app, "eboot.bin")), "new");
    EXPECT_EQ(title.info.version, "01.02");
    EXPECT_EQ(string(bytes_of(title.addcont, "ADDON00000000001/level")), "more");
}

TEST(Titles, PackagesWithUpdatesAndAddOns) {
    const auto package = [](const Bytes &param_sfo, const std::string &content_id, const std::string &file, const std::string &data, const Klicensee &key, uint32_t type) -> FilePtr {
        return std::make_shared<MemoryFile>(make_pkg(encrypted(param_sfo, file, data, key), content_id, param_sfo, { type }));
    };
    const auto title = open(
        {
            package(sfo("gd"), GAME_ID, "eboot.bin", "old", GAME_KEY, 0x15),
            package(sfo("gp", "01.10"), GAME_ID, "eboot.bin", "newest", GAME_KEY, 0x15),
            package(sfo("gp", "01.02"), GAME_ID, "eboot.bin", "newer", GAME_KEY, 0x15),
            package(sfo("ac", "01.00", ADD_ON_ID), ADD_ON_ID, "level", "more", ADD_ON_KEY, 0x16),
        },
        [](const std::string &id) { return id == GAME_ID ? Licenses{ license(id, GAME_KEY) } : id == ADD_ON_ID ? Licenses{ license(id, ADD_ON_KEY) } : Licenses(); });
    ASSERT_EQ(title.error, TitleError::none) << title.details;
    EXPECT_EQ(string(bytes_of(title.app, "eboot.bin")), "newest");
    EXPECT_EQ(string(bytes_of(title.addcont, "ADDON00000000001/level")), "more");
}

TEST(Titles, LeavesOutWhatDoesntBelongToTheGame) {
    const auto game = archive({ { "eboot.bin", text("game") }, { "sce_sys/param.sfo", sfo("gd") } });
    const auto other_update = archive({ { "eboot.bin", text("other") }, { "sce_sys/param.sfo", sfo("gp", "09.00", "x", "PCSE99999") } });
    const auto bad_id = archive({ { "data", text("x") }, { "sce_sys/param.sfo", sfo("ac", "01.00", "UP0000-PCSE00001_00-../../../../x") } });
    const auto title = open({ game, other_update, bad_id, std::make_shared<MemoryFile>(text("notes")) });
    ASSERT_EQ(title.error, TitleError::none) << title.details;
    EXPECT_EQ(string(bytes_of(title.app, "eboot.bin")), "game");
    EXPECT_TRUE(title.addcont.empty());
}

TEST(Titles, PlaysWithoutAnAddOnItHasNoLicenseFor) {
    const auto game = archive({ { "eboot.bin", text("game") }, { "sce_sys/param.sfo", sfo("gd") } });
    Files add_on;
    add(add_on, "", encrypted(sfo("ac", "01.00", ADD_ON_ID), "level", "more", ADD_ON_KEY));
    const auto title = open({ game, archive(add_on) });
    EXPECT_EQ(title.error, TitleError::none);
    EXPECT_NE(title.details.find(ADD_ON_ID), std::string::npos);
    EXPECT_TRUE(title.addcont.empty());
}
