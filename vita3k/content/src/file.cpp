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

#include <content/file.h>

#include <algorithm>
#include <cstring>

namespace content {

std::optional<std::vector<uint8_t>> read_all(File &file) {
    std::vector<uint8_t> data(file.size());
    if (file.read(0, data.data(), data.size()) != data.size())
        return std::nullopt;
    return data;
}

MemoryFile::MemoryFile(std::vector<uint8_t> data)
    : bytes(std::move(data)) {
}

uint64_t MemoryFile::size() const {
    return bytes.size();
}

size_t MemoryFile::read(uint64_t offset, void *data, size_t length) {
    if (offset >= bytes.size())
        return 0;
    const size_t count = std::min<uint64_t>(length, bytes.size() - offset);
    std::memcpy(data, bytes.data() + offset, count);
    return count;
}

Slice::Slice(FilePtr file, uint64_t start, uint64_t length)
    : file(std::move(file))
    , start(start)
    , length(length) {
}

uint64_t Slice::size() const {
    return length;
}

size_t Slice::read(uint64_t offset, void *data, size_t count) {
    if (offset >= length)
        return 0;
    return file->read(start + offset, data, std::min<uint64_t>(count, length - offset));
}

} // namespace content
