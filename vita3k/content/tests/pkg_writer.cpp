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

#include "pkg_writer.h"

#include "test_files.h"

#include <openssl/evp.h>

#include <array>
#include <cstring>

namespace test {

namespace {

using Key = std::array<uint8_t, 16>;

constexpr Key KEYS[] = {
    { 0xe3, 0x1a, 0x70, 0xc9, 0xce, 0x1d, 0xd7, 0x2b, 0xf3, 0xc0, 0x62, 0x29, 0x63, 0xf2, 0xec, 0xcb },
    { 0x42, 0x3a, 0xca, 0x3a, 0x2b, 0xd5, 0x64, 0x9f, 0x96, 0x86, 0xab, 0xad, 0x6f, 0xd8, 0x80, 0x1f },
    { 0xaf, 0x07, 0xfd, 0x59, 0x65, 0x25, 0x27, 0xba, 0xf1, 0x33, 0x89, 0x66, 0x8b, 0x17, 0xd9, 0xea },
};
// Adding to it carries over
constexpr Key IV = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 0xff, 0xff, 0xff, 0xf0 };

void put(std::vector<uint8_t> &data, size_t offset, uint64_t value, int size) {
    for (int i = 0; i < size; ++i)
        data[offset + i] = static_cast<uint8_t>(value >> 8 * (size - 1 - i));
}

std::vector<uint8_t> encrypt(const EVP_CIPHER *cipher, const Key &key, const uint8_t *iv, const std::vector<uint8_t> &data) {
    std::vector<uint8_t> result(data.size() + 16);
    int size = 0;
    auto *context = EVP_CIPHER_CTX_new();
    EVP_EncryptInit_ex(context, cipher, nullptr, key.data(), iv);
    EVP_EncryptUpdate(context, result.data(), &size, data.data(), static_cast<int>(data.size()));
    EVP_CIPHER_CTX_free(context);
    result.resize(data.size());
    return result;
}

} // namespace

std::vector<uint8_t> make_pkg(const content::Tree &folder, std::string_view content_id, std::vector<uint8_t> param_sfo, const PkgOptions &options) {
    constexpr size_t HEADERS = 0xC0 + 0x40;
    constexpr size_t ENTRY = 32;
    const auto aligned = [](size_t size) { return (size + 15) / 16 * 16; };

    std::vector<uint8_t> items(folder.entries().size() * ENTRY);
    size_t number = 0;
    for (const auto &[key, entry] : folder.entries()) {
        const size_t at = number++ * ENTRY;
        const auto data = entry.is_directory ? std::vector<uint8_t>() : bytes_of(folder, entry.path);
        put(items, at, items.size(), 4);
        put(items, at + 4, entry.path.size(), 4);
        put(items, at + 24, 0x90000000 | (entry.is_directory ? 4 : 3), 4);
        items.insert(items.end(), entry.path.begin(), entry.path.end());
        items.resize(aligned(items.size()));
        put(items, at + 8, items.size(), 8);
        put(items, at + 16, data.size(), 8);
        items.insert(items.end(), data.begin(), data.end());
        items.resize(aligned(items.size()));
    }

    const std::array<std::array<uint32_t, 4>, 3> info = { {
        { 2, 8, options.content_type, 0 },
        { 13, 8, 0, static_cast<uint32_t>(items.size()) },
        { 14, 8, static_cast<uint32_t>(HEADERS + sizeof(info)), static_cast<uint32_t>(param_sfo.size()) },
    } };
    std::vector<uint8_t> result(HEADERS);
    const size_t data_start = aligned(HEADERS + sizeof(info) + param_sfo.size());
    put(result, 0, 0x7F504B47, 4);
    put(result, 8, HEADERS, 4);
    put(result, 12, info.size(), 4);
    put(result, 20, folder.entries().size(), 4);
    put(result, 24, data_start + items.size(), 8);
    put(result, 32, data_start, 8);
    put(result, 40, items.size(), 8);
    std::memcpy(result.data() + 48, content_id.data(), content_id.size());
    std::memcpy(result.data() + 112, IV.data(), IV.size());
    put(result, 0xC0, 0x7F657874, 4);
    put(result, 0xC0 + 36, 0xC0000000 | options.key_type, 4);
    for (const auto &block : info) {
        for (const uint32_t value : block) {
            result.resize(result.size() + 4);
            put(result, result.size() - 4, value, 4);
        }
    }
    result.insert(result.end(), param_sfo.begin(), param_sfo.end());
    result.resize(data_start);

    Key key;
    const auto main_key = encrypt(EVP_aes_128_ecb(), KEYS[options.key_type - 2], nullptr, { IV.begin(), IV.end() });
    std::copy(main_key.begin(), main_key.end(), key.begin());
    const auto encrypted = encrypt(EVP_aes_128_ctr(), key, IV.data(), items);
    result.insert(result.end(), encrypted.begin(), encrypted.end());
    return result;
}

} // namespace test
