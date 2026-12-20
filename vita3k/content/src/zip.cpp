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

#include "inflate.h"

#include <content/zip.h>

#include <miniz.h>

#include <cstring>

namespace content {

namespace {

constexpr size_t LOCAL_HEADER_SIZE = 30;

size_t read_archive(void *archive, mz_uint64 offset, void *data, size_t length) {
    return static_cast<File *>(archive)->read(offset, data, length);
}

// The compressed data of an entry, which follows its local header
FilePtr entry_data(const FilePtr &archive, uint64_t header_offset, uint64_t size) {
    uint8_t header[LOCAL_HEADER_SIZE];
    if (archive->read(header_offset, header, sizeof(header)) != sizeof(header) || std::memcmp(header, "PK\3\4", 4) != 0)
        return nullptr;
    const auto u16 = [&](size_t at) { return static_cast<uint64_t>(header[at] | header[at + 1] << 8); };
    return std::make_shared<Slice>(archive, header_offset + sizeof(header) + u16(26) + u16(28), size);
}

} // namespace

std::optional<Tree> read_zip(const FilePtr &archive) {
    mz_zip_archive zip{};
    zip.m_pRead = read_archive;
    zip.m_pIO_opaque = archive.get();
    if (!mz_zip_reader_init(&zip, archive->size(), MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY))
        return std::nullopt;

    Tree tree;
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&zip); ++i) {
        mz_zip_archive_file_stat stat;
        if (!mz_zip_reader_file_stat(&zip, i, &stat))
            continue;
        if (stat.m_is_directory) {
            tree.add_directory(stat.m_filename);
            continue;
        }
        const uint64_t offset = stat.m_local_header_ofs;
        const uint64_t packed_size = stat.m_comp_size;
        const uint64_t size = stat.m_uncomp_size;
        if (stat.m_is_encrypted || (stat.m_method != 0 && stat.m_method != MZ_DEFLATED)) {
            tree.add_file(stat.m_filename, size, nullptr);
        } else if (stat.m_method == 0) {
            tree.add_file(stat.m_filename, size, [=] { return entry_data(archive, offset, size); });
        } else {
            tree.add_file(stat.m_filename, size, [=, index = make_inflate_index()]() -> FilePtr {
                auto packed = entry_data(archive, offset, packed_size);
                return packed ? make_inflated_file(std::move(packed), size, index) : nullptr;
            });
        }
    }
    mz_zip_reader_end(&zip);
    return tree;
}

} // namespace content
