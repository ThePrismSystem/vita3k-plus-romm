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

#include <miniz.h>

#include <stdexcept>

std::vector<uint8_t> test::make_zip(const std::vector<std::pair<std::string, std::vector<uint8_t>>> &files) {
    mz_zip_archive zip{};
    if (!mz_zip_writer_init_heap(&zip, 0, 0))
        throw std::runtime_error("zip");
    for (const auto &[name, data] : files) {
        const auto level = name.ends_with("z") ? MZ_DEFAULT_LEVEL : MZ_NO_COMPRESSION;
        if (!mz_zip_writer_add_mem(&zip, name.c_str(), data.data(), data.size(), level))
            throw std::runtime_error("zip entry");
    }
    void *result = nullptr;
    size_t size = 0;
    if (!mz_zip_writer_finalize_heap_archive(&zip, &result, &size))
        throw std::runtime_error("zip end");
    const auto *start = static_cast<const uint8_t *>(result);
    std::vector<uint8_t> archive(start, start + size);
    mz_free(result);
    mz_zip_writer_end(&zip);
    return archive;
}
