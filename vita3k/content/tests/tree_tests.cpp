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

#include <content/tree.h>

#include <gtest/gtest.h>

using namespace content;

namespace {

std::vector<uint8_t> bytes(std::string_view text) {
    return { text.begin(), text.end() };
}

void add(Tree &tree, std::string_view path, std::string_view text) {
    tree.add_file(path, text.size(), [data = bytes(text)] { return std::make_shared<MemoryFile>(data); });
}

std::string text_of(const Tree &tree, std::string_view path) {
    const auto file = tree.open(path);
    if (!file)
        return "(none)";
    const auto data = read_all(*file);
    return data ? std::string(data->begin(), data->end()) : "(error)";
}

std::vector<std::string> names(const Tree &tree, std::string_view path) {
    std::vector<std::string> result;
    for (const auto *entry : tree.list(path))
        result.push_back(entry->name() + (entry->is_directory ? "/" : ""));
    return result;
}

} // namespace

TEST(Files, ASliceEndsWhereItsPartOfTheFileEnds) {
    Slice slice(std::make_shared<MemoryFile>(bytes("0123456789")), 2, 5);
    char data[10] = {};
    EXPECT_EQ(slice.size(), 5u);
    EXPECT_EQ(slice.read(3, data, 10), 2u);
    EXPECT_EQ(std::string(data), "56");
    EXPECT_EQ(slice.read(5, data, 1), 0u);
    EXPECT_EQ(slice.read(~0ull, data, 1), 0u);
}

TEST(Files, ASliceBeyondTheFileCantBeReadWhole) {
    Slice slice(std::make_shared<MemoryFile>(bytes("0123")), 2, 5);
    EXPECT_FALSE(read_all(slice));
}

TEST(Trees, FindsNamesWhateverTheirCase) {
    Tree tree;
    add(tree, "Data/Level1.PSARC", "one");
    EXPECT_EQ(text_of(tree, "data/level1.psarc"), "one");
    EXPECT_EQ(text_of(tree, "DATA/LEVEL1.PSARC"), "one");
    ASSERT_NE(tree.find("data/level1.psarc"), nullptr);
    EXPECT_EQ(tree.find("data/level1.psarc")->name(), "Level1.PSARC");
    EXPECT_EQ(tree.find("data/level2.psarc"), nullptr);
}

TEST(Trees, CleansPaths) {
    Tree tree;
    add(tree, "a\\b/c.txt", "c");
    EXPECT_EQ(text_of(tree, "/a//b/./c.txt"), "c");
    EXPECT_EQ(text_of(tree, "a/x/../b/c.txt"), "c");
    EXPECT_TRUE(tree.find("a/b/")->is_directory);
    EXPECT_EQ(tree.find("../a/b/c.txt"), nullptr);
}

TEST(Trees, HasTheFoldersOnTheWayToAFile) {
    Tree tree;
    add(tree, "a/b/c.txt", "c");
    tree.add_directory("a/empty");
    EXPECT_TRUE(tree.find("")->is_directory);
    EXPECT_TRUE(tree.find("a")->is_directory);
    EXPECT_FALSE(tree.find("a/b/c.txt")->is_directory);
    EXPECT_EQ(names(tree, ""), (std::vector<std::string>{ "a/" }));
    EXPECT_EQ(names(tree, "A"), (std::vector<std::string>{ "b/", "empty/" }));
    EXPECT_EQ(names(tree, "a/empty"), std::vector<std::string>{});
    EXPECT_EQ(tree.open("a"), nullptr);
}

TEST(Trees, ListsOnlyTheFolderItself) {
    Tree tree;
    add(tree, "a/1", "");
    add(tree, "a-b/2", "");
    add(tree, "a/c/3", "");
    EXPECT_EQ(names(tree, "a"), (std::vector<std::string>{ "1", "c/" }));
}

TEST(Trees, AnUpdateReplacesFilesOfTheGame) {
    Tree game, update;
    add(game, "eboot.bin", "old");
    add(game, "data/a", "a");
    add(update, "EBOOT.BIN", "new");
    add(update, "data/b", "b");
    game.add("", update);
    EXPECT_EQ(text_of(game, "eboot.bin"), "new");
    EXPECT_EQ(names(game, "data"), (std::vector<std::string>{ "a", "b" }));
    EXPECT_EQ(names(game, "").size(), 2u);
}

TEST(Trees, TakesAFolderOutAndPutsItElsewhere) {
    Tree archive, addcont;
    add(archive, "addcont/PCSE00001/DLC1/data", "x");
    add(archive, "addcont/PCSE00001/DLC10/data", "y");
    addcont.add("DLC1", archive.below("ADDCONT/pcse00001/dlc1"));
    EXPECT_EQ(text_of(addcont, "dlc1/data"), "x");
    EXPECT_EQ(names(addcont, ""), (std::vector<std::string>{ "DLC1/" }));
}
