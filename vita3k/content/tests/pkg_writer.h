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

namespace test {

struct PkgOptions {
    uint32_t content_type = 0x15; // a game
    uint32_t key_type = 2;
};

// Packs a folder the way the PlayStation Store does
std::vector<uint8_t> make_pkg(const content::Tree &folder, std::string_view content_id, std::vector<uint8_t> param_sfo, const PkgOptions &options = {});

} // namespace test
