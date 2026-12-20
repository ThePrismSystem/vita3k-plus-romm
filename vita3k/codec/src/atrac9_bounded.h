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

#include <libatrac9.h>

#include <algorithm>
#include <array>

// Vita3K-Plus uses this function of a LibAtrac9 that it hasn't published. The decoder stops reading where its data says
// a frame ends, which is anywhere if the data is damaged. So it reads a copy, with zeros after the end.
inline int Atrac9DecodeBounded(void *handle, const unsigned char *data, int size, short *pcm, int *used) {
    constexpr int MAX_FRAME = 0x2000;
    std::array<unsigned char, 2 * MAX_FRAME> copy{};
    std::copy_n(data, std::clamp(size, 0, MAX_FRAME), copy.begin());
    const int result = Atrac9Decode(handle, copy.data(), pcm, used);
    return result == 0 && *used > size ? -1 : result;
}
