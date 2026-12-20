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

#include <content/mounts.h>

#include <algorithm>

namespace content {

OpenFile::OpenFile(FilePtr file)
    : file(std::move(file)) {
}

int64_t OpenFile::size() const {
    return static_cast<int64_t>(file->size());
}

int64_t OpenFile::read(void *data, size_t length) {
    const std::lock_guard<std::mutex> lock(mutex);
    const int64_t count = read_at(position, data, length);
    if (count > 0)
        position += count;
    return count;
}

int64_t OpenFile::read_at(int64_t offset, void *data, size_t length) {
    if (offset < 0)
        return -1;
    const size_t wanted = offset < size() ? std::min<uint64_t>(length, size() - offset) : 0;
    return file->read(offset, data, wanted) == wanted ? static_cast<int64_t>(wanted) : -1;
}

bool OpenFile::seek_to(int64_t offset) {
    if (offset < 0)
        return false;
    const std::lock_guard<std::mutex> lock(mutex);
    position = offset;
    return true;
}

int64_t OpenFile::tell() const {
    const std::lock_guard<std::mutex> lock(mutex);
    return position;
}

void Mounts::set(std::string_view folder, std::shared_ptr<const Tree> tree) {
    trees[std::string(folder)] = std::move(tree);
}

void Mounts::clear() {
    trees.clear();
}

Mounts::Found Mounts::tree_of(std::string_view path) const {
    const auto same = [](char a, char b) { return a == b || (a >= 'A' && a <= 'Z' && a + 32 == b) || (b >= 'A' && b <= 'Z' && b + 32 == a); };
    for (const auto &[folder, tree] : trees) {
        if (path.size() < folder.size() || !std::ranges::equal(path.substr(0, folder.size()), folder, same))
            continue;
        const auto rest = path.substr(folder.size());
        if (rest.empty() || rest.front() == '/')
            return { tree.get(), rest };
    }
    return {};
}

bool Mounts::contains(std::string_view path) const {
    return tree_of(path).tree != nullptr;
}

const Tree::Entry *Mounts::find(std::string_view path) const {
    const auto found = tree_of(path);
    return found.tree ? found.tree->find(found.path) : nullptr;
}

std::vector<std::string> Mounts::names_in(std::string_view path) const {
    std::vector<std::string> names;
    const auto found = tree_of(path);
    if (found.tree) {
        for (const auto *entry : found.tree->list(found.path))
            names.push_back(entry->name());
    }
    return names;
}

} // namespace content
