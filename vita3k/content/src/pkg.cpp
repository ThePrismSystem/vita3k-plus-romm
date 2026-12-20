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

#include <content/pkg.h>

#include <openssl/evp.h>

#include <algorithm>
#include <array>
#include <cstring>

namespace content {

namespace {

using Key = std::array<uint8_t, 16>;

constexpr uint32_t PKG_MAGIC = 0x7F504B47;
constexpr uint32_t EXTENDED_MAGIC = 0x7F657874;
constexpr size_t HEADER_SIZE = 0xC0 + 0x40;
constexpr size_t ITEM_SIZE = 32;
constexpr uint32_t MAX_NAME_SIZE = 4096;
constexpr uint32_t MAX_SFO_SIZE = 1024 * 1024;

enum ContentType : uint32_t {
    APP_OR_UPDATE = 0x15,
    ADD_ON = 0x16,
};

// For key types 2 to 4
constexpr std::array<Key, 3> KEYS = { {
    { 0xe3, 0x1a, 0x70, 0xc9, 0xce, 0x1d, 0xd7, 0x2b, 0xf3, 0xc0, 0x62, 0x29, 0x63, 0xf2, 0xec, 0xcb },
    { 0x42, 0x3a, 0xca, 0x3a, 0x2b, 0xd5, 0x64, 0x9f, 0x96, 0x86, 0xab, 0xad, 0x6f, 0xd8, 0x80, 0x1f },
    { 0xaf, 0x07, 0xfd, 0x59, 0x65, 0x25, 0x27, 0xba, 0xf1, 0x33, 0x89, 0x66, 0x8b, 0x17, 0xd9, 0xea },
} };

template <typename T>
T big_endian(const uint8_t *data) {
    T value = 0;
    for (size_t i = 0; i < sizeof(T); ++i)
        value = static_cast<T>(value << 8 | data[i]);
    return value;
}

using Context = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;

Key main_key(const Key &pkg_key, const Key &iv) {
    Key result{};
    int size = 0;
    const Context context(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    EVP_EncryptInit_ex(context.get(), EVP_aes_128_ecb(), nullptr, pkg_key.data(), nullptr);
    EVP_CIPHER_CTX_set_padding(context.get(), 0);
    EVP_EncryptUpdate(context.get(), result.data(), &size, iv.data(), static_cast<int>(iv.size()));
    return result;
}

// The encrypted part of a package
class Contents final : public File {
public:
    Contents(Slice encrypted, const Key &key, const Key &iv)
        : encrypted(std::move(encrypted))
        , key(key)
        , iv(iv) {
    }

    uint64_t size() const override { return encrypted.size(); }

    size_t read(uint64_t offset, void *data, size_t length) override {
        const size_t count = encrypted.read(offset, data, length);
        if (count == 0)
            return 0;
        // the counter goes up by one every 16 bytes
        Key counter = iv;
        uint64_t carry = offset / counter.size();
        for (size_t i = counter.size(); i-- > 0 && carry != 0; carry >>= 8) {
            carry += counter[i];
            counter[i] = static_cast<uint8_t>(carry);
        }
        const Context context(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
        EVP_DecryptInit_ex(context.get(), EVP_aes_128_ctr(), nullptr, key.data(), counter.data());
        int size = 0;
        uint8_t skipped[16];
        EVP_DecryptUpdate(context.get(), skipped, &size, skipped, static_cast<int>(offset % sizeof(skipped)));
        auto *bytes = static_cast<uint8_t *>(data);
        constexpr size_t AT_ONCE = 1 << 30;
        for (size_t done = 0; done < count; done += AT_ONCE)
            EVP_DecryptUpdate(context.get(), bytes + done, &size, bytes + done, static_cast<int>(std::min(AT_ONCE, count - done)));
        return count;
    }

private:
    Slice encrypted;
    const Key key;
    const Key iv;
};

} // namespace

std::optional<Package> read_pkg(const FilePtr &file) {
    uint8_t header[HEADER_SIZE];
    if (file->read(0, header, sizeof(header)) != sizeof(header) || big_endian<uint32_t>(header) != PKG_MAGIC || big_endian<uint32_t>(header + 0xC0) != EXTENDED_MAGIC)
        return std::nullopt;
    const uint32_t info_count = big_endian<uint32_t>(header + 12);
    const uint32_t item_count = big_endian<uint32_t>(header + 20);
    const uint64_t total_size = big_endian<uint64_t>(header + 24);
    const uint64_t data_offset = big_endian<uint64_t>(header + 32);
    const uint32_t key_type = header[0xC0 + 39] & 7;
    if (total_size > file->size() || data_offset > total_size || key_type < 2 || key_type > 4)
        return std::nullopt;

    uint32_t content_type = 0, items_offset = 0, sfo_offset = 0, sfo_size = 0;
    uint64_t info_offset = big_endian<uint32_t>(header + 8);
    for (uint32_t i = 0; i < info_count; ++i) {
        uint8_t info[16];
        if (file->read(info_offset, info, sizeof(info)) != sizeof(info))
            return std::nullopt;
        const uint32_t first = big_endian<uint32_t>(info + 8);
        switch (big_endian<uint32_t>(info)) {
        case 2:
            content_type = first;
            break;
        case 13:
            items_offset = first;
            break;
        case 14:
            sfo_offset = first;
            sfo_size = big_endian<uint32_t>(info + 12);
            break;
        }
        info_offset += 8 + big_endian<uint32_t>(info + 4);
    }
    if ((content_type != APP_OR_UPDATE && content_type != ADD_ON) || sfo_size > MAX_SFO_SIZE)
        return std::nullopt;

    Package package;
    package.content_id.assign(reinterpret_cast<const char *>(header) + 48, strnlen(reinterpret_cast<const char *>(header) + 48, 48));
    package.param_sfo.resize(sfo_size);
    if (file->read(sfo_offset, package.param_sfo.data(), sfo_size) != sfo_size)
        return std::nullopt;

    Key iv;
    std::memcpy(iv.data(), header + 112, iv.size());
    const auto contents = std::make_shared<Contents>(Slice(file, data_offset, total_size - data_offset), main_key(KEYS[key_type - 2], iv), iv);
    const auto is_inside = [&](uint64_t offset, uint64_t size) { return offset <= contents->size() && size <= contents->size() - offset; };
    if (!is_inside(items_offset, uint64_t(item_count) * ITEM_SIZE))
        return std::nullopt;
    std::vector<uint8_t> items(size_t(item_count) * ITEM_SIZE);
    if (contents->read(items_offset, items.data(), items.size()) != items.size())
        return std::nullopt;
    for (size_t at = 0; at < items.size(); at += ITEM_SIZE) {
        const uint8_t *item = items.data() + at;
        const uint32_t name_offset = big_endian<uint32_t>(item);
        const uint32_t name_size = big_endian<uint32_t>(item + 4);
        const uint64_t offset = big_endian<uint64_t>(item + 8);
        const uint64_t size = big_endian<uint64_t>(item + 16);
        const uint8_t type = item[27];
        std::string name(std::min(name_size, MAX_NAME_SIZE), '\0');
        if (!is_inside(offset, size) || contents->read(name_offset, name.data(), name.size()) != name_size)
            return std::nullopt;
        if (type == 4 || type == 18)
            package.files.add_directory(name);
        else
            package.files.add_file(name, size, [=] { return std::make_shared<Slice>(contents, offset, size); });
    }
    return package;
}

} // namespace content
