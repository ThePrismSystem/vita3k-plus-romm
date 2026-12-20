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
#include "test_files.h"

#include <gtest/gtest.h>

#include <cstring>
#include <thread>

using namespace content;
using namespace test;

namespace {

constexpr size_t SECTOR = 0x8000;
constexpr Klicensee KEY = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };

std::vector<PfsFile> game_files() {
    std::vector<PfsFile> files = {
        { "sce_sys/param.sfo", random_bytes(1000, 1), false },
        { "sce_sys/icon0.png", random_bytes(40000, 2), false },
        { "eboot.bin", random_bytes(3 * SECTOR + 17, 3) },
        { "data/Level1/geometry.bin", random_bytes(60 * SECTOR + 5, 4) }, // hashes on two pages
        { "data/Level1/full.bin", random_bytes(50 * SECTOR, 5) }, // fills a page of hashes
        { "data/one.bin", random_bytes(SECTOR, 6) },
        { "data/empty.bin", {} },
        { "data/tiny.bin", random_bytes(7, 7) },
    };
    for (uint32_t i = 0; i < 40; ++i)
        files.push_back({ "data/small/" + std::to_string(i), random_bytes(100 + i * 1500, 100 + i) });
    return files;
}

void expect_files(const Tree &tree, const std::vector<PfsFile> &files) {
    for (const auto &file : files) {
        const auto *entry = tree.find(file.path);
        ASSERT_NE(entry, nullptr) << file.path;
        EXPECT_EQ(entry->size, file.data.size()) << file.path;
        EXPECT_EQ(bytes_of(tree, file.path) == file.data, true) << file.path;
    }
}

DecryptedFolder decrypt(const Tree &folder, const Klicensee &key = KEY) {
    const TemporaryFolder scratch;
    auto result = decrypt_folder(folder, key, scratch.path);
    EXPECT_TRUE(std::filesystem::is_empty(scratch.path));
    return result;
}

} // namespace

TEST(EncryptedFolders, TheTestFilesAreWhatPsvpfsparserExpects) {
    const auto files = game_files();
    expect_files(decrypt_with_psvpfsparser(make_encrypted_folder(files, KEY), KEY), files);
    expect_files(decrypt_with_psvpfsparser(make_encrypted_folder(files, KEY, { 1 }), KEY), files);
}

TEST(EncryptedFolders, AreKnownByTheirFileList) {
    EXPECT_TRUE(is_encrypted(make_encrypted_folder({ { "eboot.bin", random_bytes(10, 1) } }, KEY)));
    EXPECT_FALSE(is_encrypted(Tree()));
}

TEST(EncryptedFolders, AreDecrypted) {
    const auto files = game_files();
    const auto folder = make_encrypted_folder(files, KEY);
    EXPECT_NE(bytes_of(folder, "eboot.bin"), files[2].data);
    const auto result = decrypt(folder);
    ASSERT_EQ(result.error, PfsError::none) << result.details;
    expect_files(result.files, files);
    EXPECT_EQ(result.files.find("sce_pfs"), nullptr);
    EXPECT_TRUE(result.files.find("data/small")->is_directory);
}

TEST(EncryptedFolders, AreDecryptedWithOldTables) {
    const auto files = game_files();
    const auto result = decrypt(make_encrypted_folder(files, KEY, { 1 }));
    ASSERT_EQ(result.error, PfsError::none) << result.details;
    expect_files(result.files, files);
}

TEST(EncryptedFolders, MayHaveTheirTablesInAnotherOrder) {
    const auto files = game_files();
    const auto result = decrypt(make_encrypted_folder(files, KEY, { 2, true }));
    ASSERT_EQ(result.error, PfsError::none) << result.details;
    expect_files(result.files, files);
}

TEST(EncryptedFolders, ReadAnyPartOfAFile) {
    const auto files = game_files();
    const auto &data = files[3].data;
    const auto result = decrypt(make_encrypted_folder(files, KEY));
    ASSERT_EQ(result.error, PfsError::none) << result.details;
    const auto file = result.files.open("DATA/level1/GEOMETRY.bin");
    ASSERT_TRUE(file);
    std::vector<std::thread> threads;
    for (uint32_t seed = 0; seed < 4; ++seed) {
        threads.emplace_back([&, seed] {
            std::mt19937 random(seed);
            std::vector<uint8_t> buffer(5 * SECTOR);
            for (int i = 0; i < 50; ++i) {
                const size_t offset = random() % data.size();
                const size_t length = 1 + random() % buffer.size();
                const size_t expected = std::min(length, data.size() - offset);
                EXPECT_EQ(file->read(offset, buffer.data(), length), expected);
                EXPECT_EQ(std::memcmp(buffer.data(), data.data() + offset, expected), 0) << offset;
            }
        });
    }
    for (auto &thread : threads)
        thread.join();
}

TEST(EncryptedFolders, ReadOnlyWhatIsNeeded) {
    const auto files = game_files();
    const auto encrypted = make_encrypted_folder(files, KEY);
    Tree folder;
    std::vector<std::shared_ptr<CountingFile>> opened;
    uint64_t lists = 0;
    for (const auto &[key, entry] : encrypted.entries()) {
        if (entry.is_directory)
            continue;
        if (entry.path.starts_with("sce_pfs/"))
            lists += entry.size;
        const auto file = std::make_shared<CountingFile>(bytes_of(encrypted, entry.path));
        opened.push_back(file);
        folder.add_file(entry.path, entry.size, [file] { return file; });
    }
    const auto bytes_read = [&] {
        uint64_t sum = 0;
        for (const auto &file : opened)
            sum += file->bytes_read;
        return sum;
    };

    const auto result = decrypt(folder);
    ASSERT_EQ(result.error, PfsError::none) << result.details;
    EXPECT_EQ(bytes_read(), lists);
    uint8_t byte;
    EXPECT_EQ(result.files.open("data/Level1/geometry.bin")->read(30 * SECTOR, &byte, 1), 1u);
    EXPECT_LE(bytes_read(), lists + 2 * SECTOR); // the first sector shows which hashes are the file's
}

TEST(EncryptedFolders, SayWhenTheLicenseIsForAnotherGame) {
    auto other = KEY;
    other[3] ^= 1;
    EXPECT_EQ(decrypt(make_encrypted_folder(game_files(), KEY), other).error, PfsError::wrong_license);
}

TEST(EncryptedFolders, AreDamagedWhenAFileIsMissing) {
    const auto files = game_files();
    const auto complete = make_encrypted_folder(files, KEY);
    Tree folder;
    for (const auto &[key, entry] : complete.entries()) {
        if (!entry.is_directory && entry.name() != "one.bin")
            folder.add_file(entry.path, entry.size, entry.open);
    }
    const auto result = decrypt(folder);
    EXPECT_EQ(result.error, PfsError::damaged);
    EXPECT_NE(result.details.find("one.bin"), std::string::npos) << result.details;
}

TEST(EncryptedFolders, DontHandOutDamagedData) {
    const auto files = game_files();
    const auto complete = make_encrypted_folder(files, KEY);
    auto damaged = bytes_of(complete, "data/Level1/geometry.bin");
    damaged[10 * SECTOR + 3] ^= 1;
    Tree folder = complete;
    folder.add_file("data/Level1/geometry.bin", damaged.size(), [damaged] { return std::make_shared<MemoryFile>(damaged); });
    const auto result = decrypt(folder);
    ASSERT_EQ(result.error, PfsError::none) << result.details;
    const auto file = result.files.open("data/Level1/geometry.bin");
    std::vector<uint8_t> buffer(damaged.size());
    EXPECT_EQ(file->read(5 * SECTOR, buffer.data(), buffer.size()), 5 * SECTOR);
    EXPECT_EQ(std::memcmp(buffer.data(), files[3].data.data() + 5 * SECTOR, 5 * SECTOR), 0);
    EXPECT_EQ(file->read(11 * SECTOR, buffer.data(), SECTOR), SECTOR);
}
