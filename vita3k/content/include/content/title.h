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

#include <filesystem>

namespace content {

// What a param.sfo says
struct Info {
    std::string title_id;
    std::string content_id;
    std::string category;
    std::string version;
    std::string addcont; // the title ID that the game's add-ons have
};

using ReadInfo = std::function<std::optional<Info>(const std::vector<uint8_t> &param_sfo)>;

// Returns the licenses there are for a content ID, each with the 512 bytes of a .rif or work.bin
using FindLicenses = std::function<std::vector<std::vector<uint8_t>>(const std::string &content_id)>;

enum class TitleError {
    none,
    no_game,
    missing_license,
    wrong_license,
    damaged,
};

struct Title {
    TitleError error = TitleError::none;
    std::string details; // the content ID if its license is missing or wrong, else something for the log
    Info info;
    std::vector<uint8_t> license; // empty if the game wasn't encrypted
    Tree app;
    Tree addcont; // a folder for every add-on
};

// Puts a game together from the archive or package it is in, and from others with its updates and add-ons. Puts files
// in the empty folder scratch on the way, and deletes them again.
Title open_title(const std::vector<FilePtr> &files, const ReadInfo &read_info, const FindLicenses &find_licenses, const std::filesystem::path &scratch);

} // namespace content
