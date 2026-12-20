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

#include "pfs_writer.h"

#include "test_files.h"

#include <CryptoOperationsFactory.h>
#include <F00DKeyEncryptorFactory.h>
#include <HashTree.h>
#include <NodeIcvCalculator.h>
#include <PfsCryptEngine.h>
#include <PfsCryptEngineSelectors.h>
#include <PfsFilesystem.h>
#include <PfsKeyGenerator.h>
#include <SecretGenerator.h>
#include <UnicvDbUtils.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <map>
#include <numeric>
#include <sstream>
#include <stdexcept>

#include <stdlib.h>

namespace test {

namespace {

constexpr uint32_t PAGE = EXPECTED_BLOCK_SIZE;
constexpr uint32_t SECTOR = EXPECTED_FILE_SECTOR_SIZE;
constexpr uint32_t HASH = 0x14;
constexpr uint16_t GAME_IMAGE = 1;
constexpr uint32_t FILES_SALT = 0x1234567;

struct Item {
    std::string name;
    uint32_t index;
    uint32_t parent;
    sce_ng_pfs_file_types type;
    uint32_t size;
};

using Bytes = std::vector<uint8_t>;

template <typename T>
void put(Bytes &page, size_t offset, const T &value) {
    std::memcpy(page.data() + offset, &value, sizeof(value));
}

class Writer {
public:
    Writer(const content::Klicensee &klicensee, const PfsOptions &options)
        : klicensee(klicensee)
        , options(options)
        , crypto(CryptoOperationsFactory::create(CryptoOperationsTypes::openssl))
        , f00d(F00DKeyEncryptorFactory::create(F00DEncryptorTypes::native, crypto)) {
    }

    // The list of files: a tree of pages with nine items each, where the last page has the hashes of the others
    Bytes files_db(const std::vector<Item> &items) {
        unsigned char secret[HASH];
        scePfsUtilGetSecret(crypto, f00d, secret, klicensee.data(), FILES_SALT, img_spec_to_crypto_engine_flag(GAME_IMAGE), 0, 0);

        sce_ng_pfs_header_t header{};
        std::memcpy(header.magic, MAGIC_WORD, 8);
        header.version = FILES_EXPECTED_VERSION_5;
        header.image_spec = GAME_IMAGE;
        header.pageSize = PAGE;
        header.bt_order = 0xA;
        header.files_salt = FILES_SALT;
        header.unk6 = ~0ull;

        const uint32_t pages = (items.size() + MAX_FILES_IN_BLOCK - 1) / MAX_FILES_IN_BLOCK;
        if (pages > 11)
            throw std::runtime_error("too many files for a test");
        const uint32_t root = pages - 1;
        header.root_icv_page_number = root;
        header.tailSize = pages * PAGE;

        Bytes result(PAGE);
        std::vector<Bytes> hashes;
        for (uint32_t number = 0; number < pages; ++number) {
            Bytes page(PAGE);
            const uint32_t first = number * MAX_FILES_IN_BLOCK;
            const uint32_t count = std::min<uint32_t>(MAX_FILES_IN_BLOCK, items.size() - first);
            sce_ng_pfs_block_header_t block{ number == root ? INVALID_FILE_INDEX : root, number == root ? ::root : child, count, 0 };
            put(page, 0, block);
            for (uint32_t i = 0; i < 10; ++i) {
                sce_ng_pfs_file_info_t info{ INVALID_FILE_INDEX, unexisting, 0, 0, 0 };
                if (i < count) {
                    const Item &item = items[first + i];
                    sce_ng_pfs_file_header_t name{ item.parent, {} };
                    std::memcpy(name.fileName, item.name.data(), item.name.size());
                    put(page, sizeof(block) + i * sizeof(name), name);
                    info = { item.index, item.type, 0, item.size, 0 };
                }
                put(page, sizeof(block) + 9 * sizeof(sce_ng_pfs_file_header_t) + i * sizeof(info), info);
                if (number == root && i < hashes.size())
                    std::memcpy(page.data() + PAGE - 10 * HASH + i * HASH, hashes[i].data(), HASH);
            }
            Bytes hash(HASH);
            calculate_node_icv(crypto, header, secret, &block, page.data(), hash.data());
            hashes.push_back(hash);
            result.insert(result.end(), page.begin(), page.end());
        }

        std::memcpy(header.root_icv, hashes.back().data(), HASH);
        unsigned char signature[HASH];
        crypto->hmac_sha1(header.magic, signature, 0x160, secret, HASH);
        std::memcpy(header.header_icv, signature, HASH);
        put(result, 0, header);
        return result;
    }

    void start_tables() {
        tables.assign(PAGE, 0);
    }

    // Adds the hashes of a file, and encrypts it
    void add_table(Bytes &data, sce_ng_pfs_file_types type) {
        const uint32_t salt = tables.size() / PAGE;
        const uint32_t sectors = (data.size() + SECTOR - 1) / SECTOR;
        sce_iftbl_header_t header{};
        std::memcpy(header.magic, FT_MAGIC_WORD, 8);
        header.version = options.tables_version;
        header.pageSize = PAGE;
        header.binTreeNumMaxAvail = binTreeNumMaxAvail(HASH, PAGE);
        header.nSectors = sectors;
        header.fileSectorSize = SECTOR;
        for (uint32_t i = 0; i < sizeof(header.dbseed); ++i)
            header.dbseed[i] = static_cast<uint8_t>(salt * 7 + i);
        Bytes page(PAGE);
        put(page, 0, header);
        tables.insert(tables.end(), page.begin(), page.end());
        if (sectors == 0)
            return;

        CryptEngineData keys{};
        keys.klicensee = klicensee.data();
        keys.files_salt = FILES_SALT;
        keys.icv_salt = salt;
        keys.mode_index = img_spec_to_mode_index(GAME_IMAGE);
        keys.crypto_engine_flag = img_spec_to_crypto_engine_flag(GAME_IMAGE);
        keys.fs_attr = type;
        keys.block_size = SECTOR;
        derive_keys_ctx derive{};
        derive.db_type = settings_to_db_type(keys.mode_index, keys.fs_attr);
        derive.icv_version = options.tables_version;
        if (has_dbseed(derive.db_type, derive.icv_version))
            std::memcpy(derive.dbseed, header.dbseed, HASH);
        setup_crypt_packet_keys(crypto, f00d, &keys, &derive);

        for (uint32_t first = 0; first < sectors; first += header.binTreeNumMaxAvail) {
            const uint32_t count = std::min(header.binTreeNumMaxAvail, sectors - first);
            page.assign(PAGE, 0);
            put(page, 0, sig_tbl_header_t{ binTreeSize(HASH, header.binTreeNumMaxAvail), HASH, count, 0 });
            for (uint32_t i = 0; i < count; ++i) {
                const uint32_t sector = first + i;
                uint8_t *start = data.data() + size_t(sector) * SECTOR;
                const uint32_t size = std::min<size_t>(SECTOR, data.size() - size_t(sector) * SECTOR);
                if (is_encrypted(type))
                    pfs_encrypt_unicv(crypto, f00d, keys.dec_key, keys.tweak_enc_key, uint64_t(sector) * SECTOR, size, SECTOR, start, start, keys.crypto_engine_flag, 0);
                unsigned char key[HASH];
                crypto->hmac_sha1(reinterpret_cast<const unsigned char *>(&sector), key, 4, keys.secret, HASH);
                crypto->hmac_sha1(start, page.data() + sizeof(sig_tbl_header_t) + i * HASH, size, key, HASH);
            }
            tables.insert(tables.end(), page.begin(), page.end());
        }
    }

    Bytes finish_tables() {
        sce_irodb_header_t header{};
        std::memcpy(header.magic, DB_MAGIC_WORD, 8);
        header.version = 2;
        header.blockSize = PAGE;
        header.unk2 = header.unk3 = ~0u;
        header.dataSize = tables.size() - PAGE;
        put(tables, 0, header);
        return std::move(tables);
    }

private:
    const content::Klicensee klicensee;
    const PfsOptions options;
    const std::shared_ptr<ICryptoOperations> crypto;
    const std::shared_ptr<IF00DKeyEncryptor> f00d;
    Bytes tables;
};

void add(content::Tree &tree, const std::string &path, Bytes data) {
    const auto size = data.size();
    tree.add_file(path, size, [file = std::make_shared<content::MemoryFile>(std::move(data))] { return file; });
}

} // namespace

content::Tree make_encrypted_folder(const std::vector<PfsFile> &files, const content::Klicensee &klicensee, const PfsOptions &options) {
    std::vector<Item> items;
    std::map<std::string, uint32_t> folders{ { "", 0 } };
    uint32_t next_index = 1;
    for (const auto &file : files) {
        const size_t name_start = file.path.rfind('/') + 1;
        uint32_t parent = 0;
        for (size_t start = 0; start < name_start;) {
            const size_t end = file.path.find('/', start);
            const auto [folder, is_new] = folders.try_emplace(file.path.substr(0, end), next_index);
            if (is_new)
                items.push_back({ file.path.substr(start, end - start), next_index++, parent, normal_directory, 0 });
            parent = folder->second;
            start = end + 1;
        }
        const auto type = file.encrypted ? normal_file : unencrypted_system_file_ro;
        items.push_back({ file.path.substr(name_start), next_index++, parent, type, uint32_t(file.data.size()) });
    }

    Writer writer(klicensee, options);
    content::Tree tree;
    std::vector<Bytes> data;
    for (const auto &file : files)
        data.push_back(file.data);
    std::vector<size_t> order(files.size());
    std::iota(order.begin(), order.end(), size_t(0));
    if (options.tables_in_other_order)
        std::ranges::reverse(order);
    writer.start_tables();
    for (size_t i = 1; i < folders.size(); ++i) {
        Bytes none;
        writer.add_table(none, normal_directory);
    }
    for (const size_t i : order)
        writer.add_table(data[i], files[i].encrypted ? normal_file : unencrypted_system_file_ro);
    for (size_t i = 0; i < files.size(); ++i)
        add(tree, files[i].path, std::move(data[i]));
    add(tree, "sce_pfs/unicv.db", writer.finish_tables());
    add(tree, "sce_pfs/files.db", writer.files_db(items));
    return tree;
}

content::Tree decrypt_with_psvpfsparser(const content::Tree &folder, const content::Klicensee &klicensee) {
    const TemporaryFolder temporary;
    const auto source = temporary.path / "source", target = temporary.path / "target";
    for (const auto &[key, entry] : folder.entries()) {
        const auto path = source / entry.path;
        if (entry.is_directory) {
            std::filesystem::create_directories(path);
            continue;
        }
        std::filesystem::create_directories(path.parent_path());
        const auto data = bytes_of(folder, entry.path);
        std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char *>(data.data()), data.size());
    }

    std::ostringstream output;
    const auto crypto = CryptoOperationsFactory::create(CryptoOperationsTypes::openssl);
    const auto f00d = F00DKeyEncryptorFactory::create(F00DEncryptorTypes::native, crypto);
    PfsFilesystem pfs(crypto, f00d, output, klicensee.data(), source);
    if (pfs.mount() < 0 || pfs.decrypt_files(target) < 0)
        throw std::runtime_error("psvpfsparser refuses the folder: " + output.str());

    content::Tree result;
    for (const auto &entry : std::filesystem::recursive_directory_iterator(target)) {
        const auto path = entry.path().lexically_relative(target).generic_string();
        if (entry.is_directory()) {
            result.add_directory(path);
            continue;
        }
        Bytes data(entry.file_size());
        std::ifstream(entry.path(), std::ios::binary).read(reinterpret_cast<char *>(data.data()), data.size());
        add(result, path, std::move(data));
    }
    return result;
}

static std::filesystem::path new_folder() {
    auto name = (std::filesystem::temp_directory_path() / "content-tests-XXXXXX").string();
    if (!mkdtemp(name.data()))
        throw std::runtime_error("no temporary folder");
    return name;
}

TemporaryFolder::TemporaryFolder()
    : path(new_folder()) {
}

TemporaryFolder::~TemporaryFolder() {
    std::filesystem::remove_all(path);
}

} // namespace test
