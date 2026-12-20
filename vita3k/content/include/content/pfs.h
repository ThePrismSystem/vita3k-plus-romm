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

#include <array>
#include <filesystem>

namespace content {

// The key in a game's license
using Klicensee = std::array<uint8_t, 16>;

// Whether the folder of a game, update or add-on is still encrypted
bool is_encrypted(const Tree &folder);

enum class PfsError {
    none,
    wrong_license,
    damaged,
};

struct DecryptedFolder {
    PfsError error = PfsError::none;
    std::string details; // of the error, for the log
    Tree files;
};

// The files of an encrypted folder, which are decrypted as they are read. Puts files in the empty folder scratch on
// the way, and deletes them again.
DecryptedFolder decrypt_folder(const Tree &folder, const Klicensee &klicensee, const std::filesystem::path &scratch);

} // namespace content
