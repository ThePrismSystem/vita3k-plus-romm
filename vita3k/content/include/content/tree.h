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

#include <content/file.h>

#include <functional>
#include <map>
#include <string>
#include <string_view>

namespace content {

// A read-only folder with everything below it. Names are found whatever their case, as on the Vita.
class Tree {
public:
    struct Entry {
        std::string path;
        bool is_directory = true;
        uint64_t size = 0;
        std::function<FilePtr()> open; // null if the file can't be opened

        std::string name() const;
    };

    // The folders on the way to it don't have to be added first.
    void add_file(std::string_view path, uint64_t size, std::function<FilePtr()> open);
    void add_directory(std::string_view path);
    // Adds what another folder has below path, in place of files that are already there
    void add(std::string_view path, const Tree &other);

    const Entry *find(std::string_view path) const;
    FilePtr open(std::string_view path) const;
    std::vector<const Entry *> list(std::string_view path) const;
    // What is below path, with paths that start there
    Tree below(std::string_view path) const;

    const std::map<std::string, Entry> &entries() const { return nodes; }
    bool empty() const { return nodes.empty(); }

private:
    void put(Entry entry);

    std::map<std::string, Entry> nodes; // by path in lower case
    Entry root;
};

} // namespace content
