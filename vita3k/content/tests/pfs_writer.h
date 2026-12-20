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

#include <content/pfs.h>

#include <string>
#include <vector>

namespace test {

struct PfsFile {
    std::string path;
    std::vector<uint8_t> data;
    bool encrypted = true;
};

struct PfsOptions {
    uint32_t tables_version = 2;
    bool tables_in_other_order = false;
};

// Encrypts files the way the Vita stores an installed game
content::Tree make_encrypted_folder(const std::vector<PfsFile> &files, const content::Klicensee &klicensee, const PfsOptions &options = {});

// What psvpfsparser makes of the same folder, with its own code for whole files
content::Tree decrypt_with_psvpfsparser(const content::Tree &folder, const content::Klicensee &klicensee);

// A new folder that is deleted with this
class TemporaryFolder {
public:
    TemporaryFolder();
    ~TemporaryFolder();
    const std::filesystem::path path;
};

} // namespace test
