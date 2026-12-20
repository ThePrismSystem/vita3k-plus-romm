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

#include <algorithm>

namespace content {

namespace {

// Without empty, "." and ".." parts; nothing if it leaves the folder
std::optional<std::string> clean(std::string_view path) {
    std::string result;
    while (!path.empty()) {
        const size_t end = std::min(path.find_first_of("/\\"), path.size());
        const auto part = path.substr(0, end);
        path.remove_prefix(std::min(end + 1, path.size()));
        if (part.empty() || part == ".")
            continue;
        if (part == "..") {
            if (result.empty())
                return std::nullopt;
            const size_t parent = result.rfind('/');
            result.resize(parent == std::string::npos ? 0 : parent);
            continue;
        }
        if (!result.empty())
            result += '/';
        result += part;
    }
    return result;
}

std::string lower(std::string_view text) {
    std::string result(text);
    for (char &c : result) {
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    }
    return result;
}

std::string joined(const std::string &folder, const std::string &path) {
    if (folder.empty() || path.empty())
        return folder + path;
    return folder + '/' + path;
}

} // namespace

std::string Tree::Entry::name() const {
    return path.substr(path.rfind('/') + 1);
}

void Tree::put(Entry entry) {
    for (size_t slash = entry.path.find('/'); slash != std::string::npos; slash = entry.path.find('/', slash + 1)) {
        const auto folder = entry.path.substr(0, slash);
        nodes.try_emplace(lower(folder), Entry{ folder });
    }
    auto &node = nodes[lower(entry.path)];
    node = std::move(entry);
}

void Tree::add_file(std::string_view path, uint64_t size, std::function<FilePtr()> open) {
    const auto name = clean(path);
    if (name && !name->empty())
        put({ *name, false, size, std::move(open) });
}

void Tree::add_directory(std::string_view path) {
    const auto name = clean(path);
    if (name && !name->empty())
        put({ *name });
}

void Tree::add(std::string_view path, const Tree &other) {
    const auto folder = clean(path);
    if (!folder)
        return;
    if (!folder->empty())
        add_directory(*folder);
    for (const auto &[key, entry] : other.nodes) {
        Entry copy = entry;
        copy.path = joined(*folder, entry.path);
        put(std::move(copy));
    }
}

const Tree::Entry *Tree::find(std::string_view path) const {
    const auto name = clean(path);
    if (!name)
        return nullptr;
    if (name->empty())
        return &root;
    const auto node = nodes.find(lower(*name));
    return node == nodes.end() ? nullptr : &node->second;
}

FilePtr Tree::open(std::string_view path) const {
    const auto *entry = find(path);
    return entry && entry->open ? entry->open() : nullptr;
}

std::vector<const Tree::Entry *> Tree::list(std::string_view path) const {
    std::vector<const Entry *> result;
    const auto *folder = find(path);
    if (!folder || !folder->is_directory)
        return result;
    const std::string prefix = folder->path.empty() ? "" : lower(folder->path) + '/';
    for (auto node = nodes.lower_bound(prefix); node != nodes.end() && node->first.starts_with(prefix); ++node) {
        if (node->first.find('/', prefix.size()) == std::string::npos)
            result.push_back(&node->second);
    }
    return result;
}

Tree Tree::below(std::string_view path) const {
    Tree result;
    const auto *folder = find(path);
    if (!folder || !folder->is_directory)
        return result;
    if (folder->path.empty())
        return *this;
    const std::string prefix = lower(folder->path) + '/';
    for (auto node = nodes.lower_bound(prefix); node != nodes.end() && node->first.starts_with(prefix); ++node) {
        Entry entry = node->second;
        entry.path = entry.path.substr(prefix.size());
        result.put(std::move(entry));
    }
    return result;
}

} // namespace content
