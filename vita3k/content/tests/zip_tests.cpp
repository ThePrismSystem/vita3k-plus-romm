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

#include "test_files.h"

#include <content/zip.h>

#include <gtest/gtest.h>

#include <cstring>
#include <thread>

using namespace content;
using namespace test;

namespace {

constexpr size_t MIB = 1024 * 1024;

void expect_random_reads_match(File &file, const std::vector<uint8_t> &data, uint32_t seed) {
    std::mt19937 random(seed);
    std::vector<uint8_t> buffer(300000);
    for (int i = 0; i < 60; ++i) {
        const size_t offset = random() % data.size();
        const size_t length = 1 + random() % buffer.size();
        const size_t expected = std::min(length, data.size() - offset);
        ASSERT_EQ(file.read(offset, buffer.data(), length), expected) << offset;
        ASSERT_EQ(std::memcmp(buffer.data(), data.data() + offset, expected), 0) << offset;
    }
}

} // namespace

TEST(Zips, ListsAndReadsTheirFiles) {
    const auto stored = random_bytes(100000, 1);
    const auto packed = compressible_bytes(200000, 2);
    const auto tree = read_zip(std::make_shared<MemoryFile>(make_zip({ { "app/stored", stored }, { "app/z", packed }, { "folder/", {} }, { "empty", {} } })));
    ASSERT_TRUE(tree);
    EXPECT_EQ(tree->find("app/stored")->size, stored.size());
    EXPECT_EQ(tree->find("app/z")->size, packed.size());
    EXPECT_TRUE(tree->find("folder")->is_directory);
    EXPECT_EQ(bytes_of(*tree, "app/stored"), stored);
    EXPECT_EQ(bytes_of(*tree, "app/z"), packed);
    ASSERT_TRUE(tree->open("empty"));
    EXPECT_EQ(tree->open("empty")->size(), 0u);
}

TEST(Zips, ReadsOnlyWhatIsNeededOfAStoredFile) {
    const auto data = random_bytes(20 * MIB, 3);
    const auto archive = std::make_shared<CountingFile>(make_zip({ { "big", data } }));
    const auto tree = read_zip(archive);
    ASSERT_TRUE(tree);
    uint8_t piece[1000];
    EXPECT_EQ(tree->open("big")->read(15 * MIB, piece, sizeof(piece)), sizeof(piece));
    EXPECT_EQ(std::memcmp(piece, data.data() + 15 * MIB, sizeof(piece)), 0);
    EXPECT_LT(archive->bytes_read, 100000u);
}

TEST(Zips, ReadsAnyPartOfACompressedFile) {
    const auto data = compressible_bytes(20 * MIB + 123, 4);
    const auto tree = read_zip(std::make_shared<MemoryFile>(make_zip({ { "z", data } })));
    ASSERT_TRUE(tree);
    expect_random_reads_match(*tree->open("z"), data, 5);
    EXPECT_EQ(bytes_of(*tree, "z"), data);
}

TEST(Zips, StartsNearAPartOfACompressedFileItHasPassed) {
    const auto data = compressible_bytes(40 * MIB, 6);
    const auto archive = std::make_shared<CountingFile>(make_zip({ { "z", data } }));
    const auto tree = read_zip(archive);
    ASSERT_TRUE(tree);
    uint8_t byte;
    ASSERT_EQ(tree->open("z")->read(data.size() - 1, &byte, 1), 1u);

    // also once it was closed and opened again
    const auto file = tree->open("z");
    archive->bytes_read = 0;
    ASSERT_EQ(file->read(30 * MIB, &byte, 1), 1u);
    EXPECT_EQ(byte, data[30 * MIB]);
    EXPECT_LT(archive->bytes_read, 4 * MIB);
}

TEST(Zips, SeveralThreadsReadACompressedFile) {
    const auto data = compressible_bytes(6 * MIB, 7);
    const auto tree = read_zip(std::make_shared<MemoryFile>(make_zip({ { "z", data } })));
    ASSERT_TRUE(tree);
    const auto file = tree->open("z");
    std::vector<std::thread> threads;
    for (uint32_t i = 0; i < 4; ++i)
        threads.emplace_back([&, i] { expect_random_reads_match(*file, data, i); });
    for (auto &thread : threads)
        thread.join();
}

TEST(Zips, GoesOnAfterTheArchiveCouldntBeRead) {
    const auto data = compressible_bytes(MIB, 8);
    const auto archive = std::make_shared<CountingFile>(make_zip({ { "z", data } }));
    const auto tree = read_zip(archive);
    ASSERT_TRUE(tree);
    const auto file = tree->open("z");
    std::vector<uint8_t> buffer(data.size());
    archive->readable = archive->size() / 2;
    const size_t count = file->read(0, buffer.data(), buffer.size());
    EXPECT_GT(count, 0u);
    EXPECT_LT(count, buffer.size());
    archive->readable = archive->size();
    EXPECT_EQ(bytes_of(*tree, "z"), data);
    EXPECT_EQ(file->read(0, buffer.data(), buffer.size()), buffer.size());
    EXPECT_EQ(buffer, data);
}

TEST(Zips, RefusesOtherFiles) {
    EXPECT_FALSE(read_zip(std::make_shared<MemoryFile>(random_bytes(100000, 9))));
    EXPECT_FALSE(read_zip(std::make_shared<MemoryFile>(std::vector<uint8_t>())));
}
