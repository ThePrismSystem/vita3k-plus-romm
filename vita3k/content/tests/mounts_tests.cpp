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

#include <content/mounts.h>

#include <gtest/gtest.h>

using namespace content;
using namespace test;

namespace {

FilePtr text(std::string_view value) {
    return std::make_shared<MemoryFile>(std::vector<uint8_t>(value.begin(), value.end()));
}

std::shared_ptr<const Tree> game() {
    auto tree = std::make_shared<Tree>();
    tree->add_file("eboot.bin", 4, [] { return text("game"); });
    tree->add_file("Data/a", 1, [] { return text("a"); });
    return tree;
}

} // namespace

TEST(Mounts, FindTheFilesOfAFolder) {
    Mounts mounts;
    mounts.set("app/PCSE00001", game());
    ASSERT_NE(mounts.find("app/PCSE00001/eboot.bin"), nullptr);
    EXPECT_EQ(mounts.find("app/PCSE00001/eboot.bin")->size, 4u);
    EXPECT_NE(mounts.find("APP/pcse00001//data/A"), nullptr);
    EXPECT_TRUE(mounts.find("app/PCSE00001")->is_directory);
    EXPECT_TRUE(mounts.find("app/PCSE00001/")->is_directory);
    EXPECT_EQ(mounts.find("app/PCSE00001/other"), nullptr);
    EXPECT_EQ(mounts.names_in("app/PCSE00001"), (std::vector<std::string>{ "Data", "eboot.bin" }));
}

TEST(Mounts, LeaveOtherFoldersAlone) {
    Mounts mounts;
    mounts.set("app/PCSE00001", game());
    EXPECT_TRUE(mounts.contains("app/PCSE00001/new"));
    for (const auto *path : { "", "app", "app/PCSE00001x/eboot.bin", "app/PCSE00002/eboot.bin", "eboot.bin" }) {
        EXPECT_FALSE(mounts.contains(path)) << path;
        EXPECT_EQ(mounts.find(path), nullptr) << path;
    }
}

TEST(Mounts, AreGoneOnceTheyAreCleared) {
    Mounts mounts;
    mounts.set("app/PCSE00001", game());
    mounts.clear();
    EXPECT_FALSE(mounts.contains("app/PCSE00001"));
    EXPECT_EQ(mounts.find("app/PCSE00001/eboot.bin"), nullptr);
}

TEST(OpenFiles, KeepAPosition) {
    OpenFile file(text("0123456789"));
    char data[20] = {};
    EXPECT_EQ(file.size(), 10);
    EXPECT_EQ(file.read(data, 4), 4);
    EXPECT_EQ(file.tell(), 4);
    EXPECT_EQ(file.read_at(8, data, 5), 2);
    EXPECT_EQ(std::string(data, 4), "8923");
    EXPECT_EQ(file.tell(), 4);
    EXPECT_TRUE(file.seek_to(7));
    EXPECT_EQ(file.read(data, 5), 3);
    EXPECT_EQ(file.tell(), 10);
    EXPECT_EQ(file.read(data, 5), 0);
}

TEST(OpenFiles, MayStandAfterTheEnd) {
    OpenFile file(text("0123"));
    char byte;
    EXPECT_FALSE(file.seek_to(-1));
    EXPECT_TRUE(file.seek_to(100));
    EXPECT_EQ(file.tell(), 100);
    EXPECT_EQ(file.read(&byte, 1), 0);
    EXPECT_EQ(file.read_at(-1, &byte, 1), -1);
}

TEST(OpenFiles, SayWhenAReadFails) {
    const auto source = std::make_shared<CountingFile>(random_bytes(100, 1));
    OpenFile file(source);
    source->readable = 10;
    char data[50];
    EXPECT_EQ(file.read(data, sizeof(data)), -1);
    EXPECT_EQ(file.tell(), 0);
    source->readable = 100;
    EXPECT_EQ(file.read(data, sizeof(data)), 50);
}
