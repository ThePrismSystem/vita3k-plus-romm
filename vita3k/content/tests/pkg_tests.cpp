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

#include "pkg_writer.h"
#include "test_files.h"

#include <content/pkg.h>

#include <gtest/gtest.h>

#include <cstring>

using namespace content;
using namespace test;

namespace {

constexpr auto CONTENT_ID = "UP0000-PCSE00001_00-0123456789ABCDEF";

Tree folder() {
    Tree tree;
    for (const auto &[path, size] : { std::pair("eboot.bin", 100003), { "sce_sys/param.sfo", 50 }, { "data/empty", 0 } })
        tree.add_file(path, size, [=] { return std::make_shared<MemoryFile>(random_bytes(size, size)); });
    return tree;
}

} // namespace

TEST(Packages, HaveAllTheirFiles) {
    const auto sfo = random_bytes(321, 1);
    for (const uint32_t key_type : { 2, 3, 4 }) {
        const auto package = read_pkg(std::make_shared<MemoryFile>(make_pkg(folder(), CONTENT_ID, sfo, { 0x15, key_type })));
        ASSERT_TRUE(package) << key_type;
        EXPECT_EQ(package->content_id, CONTENT_ID);
        EXPECT_EQ(package->param_sfo, sfo);
        EXPECT_EQ(bytes_of(package->files, "eboot.bin"), random_bytes(100003, 100003));
        EXPECT_EQ(bytes_of(package->files, "SCE_SYS/param.sfo"), random_bytes(50, 50));
        EXPECT_EQ(package->files.find("data/empty")->size, 0u);
        EXPECT_TRUE(package->files.find("data")->is_directory);
        EXPECT_EQ(package->files.entries().size(), folder().entries().size());
    }
}

TEST(Packages, AreReadWhereTheyAreNeeded) {
    const auto source = std::make_shared<CountingFile>(make_pkg(folder(), CONTENT_ID, random_bytes(10, 1)));
    const auto package = read_pkg(source);
    ASSERT_TRUE(package);
    EXPECT_LT(source->bytes_read, 2000u);
    const auto data = random_bytes(100003, 100003);
    const auto file = package->files.open("eboot.bin");
    std::mt19937 random(1);
    for (int i = 0; i < 100; ++i) {
        uint8_t piece[100];
        const size_t offset = random() % data.size();
        const size_t count = std::min<size_t>(1 + random() % sizeof(piece), data.size() - offset);
        ASSERT_EQ(file->read(offset, piece, count), count);
        ASSERT_EQ(std::memcmp(piece, data.data() + offset, count), 0);
    }
    EXPECT_LT(source->bytes_read, 2000u + 100 * 132);
    EXPECT_EQ(file->read(data.size() - 3, std::vector<uint8_t>(10).data(), 10), 3u);
}

TEST(Packages, RefusesOtherFiles) {
    EXPECT_FALSE(read_pkg(std::make_shared<MemoryFile>(random_bytes(5000, 1))));
    EXPECT_FALSE(read_pkg(std::make_shared<MemoryFile>(std::vector<uint8_t>())));
    EXPECT_FALSE(read_pkg(std::make_shared<MemoryFile>(make_pkg(folder(), CONTENT_ID, {}, { 0x1F })))); // a theme
}

TEST(Packages, RefusesADamagedOne) {
    auto data = make_pkg(folder(), CONTENT_ID, random_bytes(10, 1));
    data.resize(data.size() / 2);
    EXPECT_FALSE(read_pkg(std::make_shared<MemoryFile>(data)));
}
