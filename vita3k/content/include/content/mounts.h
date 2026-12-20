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

#pragma once

#include <content/tree.h>

#include <mutex>

namespace content {

// A file that a game has opened
class OpenFile {
public:
    explicit OpenFile(FilePtr file);
    int64_t size() const;
    // Moves the position
    int64_t read(void *data, size_t length);
    int64_t read_at(int64_t offset, void *data, size_t length);
    bool seek_to(int64_t offset);
    int64_t tell() const;

private:
    const FilePtr file;
    mutable std::mutex mutex;
    int64_t position = 0;
};

// Folders of ux0 whose files come from somewhere else, in addition to those the folder has
class Mounts {
public:
    void set(std::string_view folder, std::shared_ptr<const Tree> tree);
    void clear();

    // Whether the path is one of the folders, or in one
    bool contains(std::string_view path) const;
    const Tree::Entry *find(std::string_view path) const;
    std::vector<std::string> names_in(std::string_view path) const;

private:
    struct Found {
        const Tree *tree = nullptr;
        std::string_view path; // in the tree
    };
    Found tree_of(std::string_view path) const;

    std::map<std::string, std::shared_ptr<const Tree>> trees;
};

} // namespace content
