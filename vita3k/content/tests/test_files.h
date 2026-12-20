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

#include <algorithm>
#include <atomic>
#include <random>
#include <string>

namespace test {

inline std::vector<uint8_t> random_bytes(size_t size, uint32_t seed) {
    std::mt19937 random(seed);
    std::vector<uint8_t> data(size);
    for (auto &byte : data)
        byte = static_cast<uint8_t>(random());
    return data;
}

// Half the size once it's compressed
inline std::vector<uint8_t> compressible_bytes(size_t size, uint32_t seed) {
    auto data = random_bytes(size, seed);
    for (auto &byte : data)
        byte = "0123456789abcdef"[byte & 15];
    return data;
}

// Counts what is read from it, and can't be read from a certain offset on
class CountingFile final : public content::File {
public:
    explicit CountingFile(std::vector<uint8_t> data)
        : file(std::move(data)) {
    }
    uint64_t size() const override { return file.size(); }
    size_t read(uint64_t offset, void *data, size_t length) override {
        const uint64_t end = readable;
        const size_t count = offset < end ? file.read(offset, data, std::min<uint64_t>(length, end - offset)) : 0;
        bytes_read += count;
        return count;
    }

    std::atomic<uint64_t> bytes_read = 0;
    std::atomic<uint64_t> readable = ~0ull;

private:
    content::MemoryFile file;
};

// Zips the files; compressed if their names end with "z"
std::vector<uint8_t> make_zip(const std::vector<std::pair<std::string, std::vector<uint8_t>>> &files);

inline std::vector<uint8_t> bytes_of(const content::Tree &tree, std::string_view path) {
    const auto file = tree.open(path);
    if (!file)
        return {};
    return content::read_all(*file).value_or(std::vector<uint8_t>());
}

} // namespace test
