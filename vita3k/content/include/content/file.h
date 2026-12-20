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

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

// RomM: a game that is read from somewhere else than the emulated file system, such as an archive in RomM
namespace content {

class File {
public:
    virtual ~File() = default;
    virtual uint64_t size() const = 0;
    // Reads up to length bytes, fewer at the end of the file or after an error. Several threads can read at once.
    virtual size_t read(uint64_t offset, void *data, size_t length) = 0;
};

using FilePtr = std::shared_ptr<File>;

// Nothing if the file can't be read to its end
std::optional<std::vector<uint8_t>> read_all(File &file);

class MemoryFile final : public File {
public:
    explicit MemoryFile(std::vector<uint8_t> data);
    uint64_t size() const override;
    size_t read(uint64_t offset, void *data, size_t length) override;

private:
    std::vector<uint8_t> bytes;
};

// A part of another file
class Slice final : public File {
public:
    Slice(FilePtr file, uint64_t start, uint64_t length);
    uint64_t size() const override;
    size_t read(uint64_t offset, void *data, size_t length) override;

private:
    FilePtr file;
    uint64_t start;
    uint64_t length;
};

} // namespace content
