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

#include <content/pfs.h>

#include <CryptoOperationsFactory.h>
#include <F00DKeyEncryptorFactory.h>
#include <FilesDbParser.h>
#include <PfsCryptEngine.h>
#include <PfsKeyGenerator.h>
#include <SecretGenerator.h>
#include <UnicvDbParser.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <list>
#include <mutex>
#include <sstream>

namespace content {

namespace {

constexpr uint32_t SECTOR = EXPECTED_FILE_SECTOR_SIZE;
constexpr uint32_t HASH = EXPECTED_SIGNATURE_SIZE;
constexpr auto FILE_LIST = "sce_pfs/files.db";
constexpr auto HASH_TABLES = "sce_pfs/unicv.db";

using Hash = std::array<uint8_t, HASH>;

// psvpfsparser's cryptography, which one thread can use at a time
struct Crypto {
    std::shared_ptr<ICryptoOperations> operations = CryptoOperationsFactory::create(CryptoOperationsTypes::openssl);
    std::shared_ptr<IF00DKeyEncryptor> f00d = F00DKeyEncryptorFactory::create(F00DEncryptorTypes::native, operations);
};

struct FolderKeys {
    Klicensee klicensee;
    uint32_t files_salt;
    uint16_t image_spec;
    uint16_t key_id;
};

// The hashes of a file's sectors
struct Table {
    uint32_t salt;
    uint32_t version;
    uint32_t sectors;
    Hash seed;
    std::vector<uint8_t> hashes;
};

uint32_t sector_count(uint64_t size) {
    return static_cast<uint32_t>((size + SECTOR - 1) / SECTOR);
}

// Nothing in the folder says which table belongs to which file. The hash of a file's first sector does, so a file is
// looked up when it is opened.
class Tables {
public:
    Tables(const FolderKeys &keys, std::vector<Table> all)
        : keys(keys)
        , tables(std::move(all))
        , first_hash_keys(tables.size())
        , taken(tables.size()) {
    }

    // The number is that of the file among those that aren't empty.
    const Table *of_file(uint32_t number, File &file) {
        {
            const std::lock_guard<std::mutex> lock(mutex);
            if (const auto known = found.find(number); known != found.end())
                return &tables[known->second];
        }
        const uint32_t sectors = sector_count(file.size());
        std::vector<uint8_t> start(std::min<uint64_t>(SECTOR, file.size()));
        if (file.read(0, start.data(), start.size()) != start.size())
            return nullptr;

        const std::lock_guard<std::mutex> lock(mutex);
        if (const auto known = found.find(number); known != found.end())
            return &tables[known->second];
        // The tables tend to have the order of the files.
        const int64_t likely = int64_t(number) + distance;
        std::vector<std::pair<int64_t, uint32_t>> candidates;
        for (uint32_t i = 0; i < tables.size(); ++i) {
            if (!taken[i] && tables[i].sectors == sectors)
                candidates.emplace_back(std::abs(i - likely), i);
        }
        std::ranges::sort(candidates);
        for (const auto &[away, i] : candidates) {
            if (first_hash(i, start) != 0)
                continue;
            taken[i] = true;
            found[number] = i;
            distance = int64_t(i) - number;
            return &tables[i];
        }
        return nullptr;
    }

    const FolderKeys keys;

private:
    // Compares like memcmp
    int first_hash(uint32_t table, const std::vector<uint8_t> &sector) {
        auto &key = first_hash_keys[table];
        if (!key) {
            Hash secret;
            scePfsUtilGetSecret(crypto.operations, crypto.f00d, secret.data(), keys.klicensee.data(), keys.files_salt,
                img_spec_to_crypto_engine_flag(keys.image_spec), tables[table].salt, 0);
            const uint32_t number = 0;
            key.emplace();
            crypto.operations->hmac_sha1(reinterpret_cast<const uint8_t *>(&number), key->data(), sizeof(number), secret.data(), HASH);
        }
        Hash hash;
        crypto.operations->hmac_sha1(sector.data(), hash.data(), static_cast<int>(sector.size()), key->data(), HASH);
        return std::memcmp(hash.data(), tables[table].hashes.data(), HASH);
    }

    std::mutex mutex;
    Crypto crypto;
    std::vector<Table> tables;
    std::vector<std::optional<Hash>> first_hash_keys;
    std::vector<bool> taken;
    std::map<uint32_t, uint32_t> found; // tables by file
    int64_t distance = 0;
};

class DecryptedFile final : public File {
public:
    DecryptedFile(FilePtr encrypted, std::shared_ptr<Tables> tables, const Table &table, uint16_t attributes)
        : encrypted(std::move(encrypted))
        , tables(std::move(tables))
        , table(table) {
        const auto &folder = this->tables->keys;
        keys.klicensee = folder.klicensee.data();
        keys.files_salt = folder.files_salt;
        keys.icv_salt = table.salt;
        keys.mode_index = img_spec_to_mode_index(folder.image_spec);
        keys.crypto_engine_flag = img_spec_to_crypto_engine_flag(folder.image_spec) | CRYPTO_ENGINE_THROW_ERROR;
        keys.key_id = folder.key_id;
        keys.fs_attr = attributes;
        keys.block_size = SECTOR;

        derive_keys_ctx derive{};
        derive.db_type = settings_to_db_type(keys.mode_index, keys.fs_attr);
        derive.icv_version = table.version;
        if (has_dbseed(derive.db_type, derive.icv_version))
            std::memcpy(derive.dbseed, table.seed.data(), HASH);
        setup_crypt_packet_keys(crypto.operations, crypto.f00d, &keys, &derive);
    }

    uint64_t size() const override { return encrypted->size(); }

    size_t read(uint64_t offset, void *data, size_t count) override {
        if (offset >= size())
            return 0;
        count = std::min<uint64_t>(count, size() - offset);
        const std::lock_guard<std::mutex> lock(mutex);
        size_t done = 0;
        while (done < count) {
            const uint64_t position = offset + done;
            const uint32_t number = position / SECTOR;
            const auto *sector = kept_sector(number);
            if (!sector) {
                const uint32_t last = (offset + count - 1) / SECTOR;
                if (!decrypt(number, std::min(last - number + 1, SECTORS_AT_ONCE), position, static_cast<uint8_t *>(data) + done, count - done, done))
                    break;
                continue;
            }
            const size_t start = position % SECTOR;
            const size_t part = std::min(count - done, sector->size() - start);
            std::memcpy(static_cast<uint8_t *>(data) + done, sector->data() + start, part);
            done += part;
        }
        return done;
    }

private:
    static constexpr uint32_t SECTORS_AT_ONCE = 32;
    static constexpr size_t SECTORS_KEPT = 4;

    struct Sector {
        uint32_t number;
        std::vector<uint8_t> data;
    };

    const std::vector<uint8_t> *kept_sector(uint32_t number) {
        const auto sector = std::ranges::find(kept, number, &Sector::number);
        if (sector == kept.end())
            return nullptr;
        kept.splice(kept.begin(), kept, sector);
        return &kept.front().data;
    }

    // Decrypts sectors from the one that position is in, and adds what it copied of them to done. Only a sector that
    // is read in part is kept. False if a sector can't be read or its hash is wrong.
    bool decrypt(uint32_t first, uint32_t sectors, uint64_t position, uint8_t *target, size_t wanted, size_t &done) {
        const uint64_t start = uint64_t(first) * SECTOR;
        buffer.resize(std::min<uint64_t>(uint64_t(sectors) * SECTOR, size() - start));
        buffer.resize(encrypted->read(start, buffer.data(), buffer.size()));
        for (uint32_t i = 0; i < sectors; ++i) {
            const uint64_t sector_start = start + uint64_t(i) * SECTOR;
            const uint32_t length = std::min<uint64_t>(SECTOR, size() - sector_start);
            const size_t in_buffer = size_t(i) * SECTOR;
            if (in_buffer + length > buffer.size() || !decrypt_sector(first + i, buffer.data() + in_buffer, length))
                return false;
            const size_t skipped = i == 0 ? position - start : 0;
            const size_t part = std::min<size_t>(wanted, length - skipped);
            std::memcpy(target, buffer.data() + in_buffer + skipped, part);
            target += part;
            wanted -= part;
            done += part;
            if (part < length) {
                if (kept.size() == SECTORS_KEPT)
                    kept.pop_back();
                kept.push_front({ first + i, { buffer.begin() + in_buffer, buffer.begin() + in_buffer + length } });
            }
        }
        return true;
    }

    bool decrypt_sector(uint32_t number, uint8_t *data, uint32_t length) {
        if (number >= table.sectors)
            return false;
        CryptEngineSubctx sector{};
        sector.opt_code = CRYPT_ENGINE_READ;
        sector.data = &keys;
        sector.nBlocks = 1;
        sector.sector_base = number;
        sector.tail_size = length;
        sector.signature_table = const_cast<uint8_t *>(table.hashes.data()) + size_t(number) * HASH;
        sector.work_buffer0 = data;
        sector.work_buffer1 = data;
        CryptEngineWorkCtx work{ &sector, 0 };
        pfs_decrypt(crypto.operations, crypto.f00d, &work);
        return work.error >= 0;
    }

    const FilePtr encrypted;
    const std::shared_ptr<Tables> tables; // owns the table
    const Table &table;

    std::mutex mutex;
    Crypto crypto;
    CryptEngineData keys{};
    std::vector<uint8_t> buffer;
    std::list<Sector> kept; // the last used one first
};

bool copy_to(const Tree &folder, const char *path, const std::filesystem::path &target) {
    const auto file = folder.open(path);
    const auto data = file ? read_all(*file) : std::nullopt;
    if (!data)
        return false;
    std::ofstream output(target / path, std::ios::binary);
    output.write(reinterpret_cast<const char *>(data->data()), data->size());
    return output.good();
}

// psvpfsparser reads the lists from a real folder, and checks that it has the listed files with the right sizes.
bool make_stand_in(const Tree &folder, const std::filesystem::path &target) {
    std::filesystem::create_directories(target / "sce_pfs");
    for (const auto &[key, entry] : folder.entries()) {
        if (key == "sce_pfs" || key.starts_with("sce_pfs/"))
            continue;
        if (entry.is_directory) {
            std::filesystem::create_directories(target / entry.path);
        } else {
            std::ofstream(target / entry.path, std::ios::binary);
            std::filesystem::resize_file(target / entry.path, entry.size);
        }
    }
    return copy_to(folder, FILE_LIST, target) && copy_to(folder, HASH_TABLES, target);
}

std::vector<Table> read_tables(const sce_idb_base_t &database) {
    std::vector<Table> result;
    for (const auto &table : database.m_tables) {
        const auto header = table->get_header();
        if (header->get_numSectors() == 0)
            continue;
        auto &copy = result.emplace_back(Table{ table->get_icv_salt(), header->get_version(), header->get_numSectors() });
        std::memcpy(copy.seed.data(), header->get_dbseed(), HASH);
        copy.hashes.reserve(size_t(copy.sectors) * HASH);
        for (const auto &block : table->m_blocks) {
            for (const auto &signature : block.m_signatures)
                copy.hashes.insert(copy.hashes.end(), signature.m_data.begin(), signature.m_data.end());
        }
    }
    return result;
}

std::string last_line(std::string text) {
    while (!text.empty() && text.back() == '\n')
        text.pop_back();
    return text.substr(text.rfind('\n') + 1);
}

DecryptedFolder read_folder(const Tree &folder, const Klicensee &klicensee, const std::filesystem::path &stand_in) {
    std::ostringstream output;
    const auto failed = [&](PfsError error) { return DecryptedFolder{ error, last_line(output.str()) }; };

    if (!make_stand_in(folder, stand_in)) {
        output << "The lists of an encrypted folder can't be read";
        return failed(PfsError::damaged);
    }
    const Crypto crypto;
    FilesDbParser files(crypto.operations, crypto.f00d, output, klicensee.data(), stand_in);
    if (files.parse() < 0)
        return failed(output.str().find("header signature is invalid") == std::string::npos ? PfsError::damaged : PfsError::wrong_license);
    UnicvDbParser hashes(stand_in, output);
    if (hashes.parse() < 0)
        return failed(PfsError::damaged);

    const auto &header = files.get_header();
    const auto tables = std::make_shared<Tables>(FolderKeys{ klicensee, header.files_salt, header.image_spec, header.key_id }, read_tables(*hashes.get_idatabase()));
    DecryptedFolder result;
    const auto path_of = [&](const sce_junction &path) { return path.get_value().lexically_relative(stand_in).generic_string(); };
    for (const auto &directory : files.get_dirs())
        result.files.add_directory(path_of(directory.path()));
    uint32_t number = 0;
    for (const auto &file : files.get_files()) {
        const auto path = path_of(file.path());
        const auto *entry = folder.find(path);
        if (!entry)
            continue;
        const uint64_t size = file.file.m_info.header.size;
        const uint16_t attributes = file.file.m_info.get_original_type();
        const bool plain = entry->size == 0 || ::is_unencrypted(file.file.m_info.header.type);
        result.files.add_file(path, size, [=, open = entry->open, number = entry->size == 0 ? 0 : number++]() -> FilePtr {
            auto encrypted = open ? open() : nullptr;
            if (!encrypted || plain)
                return encrypted;
            const auto *table = tables->of_file(number, *encrypted);
            return table ? std::make_shared<DecryptedFile>(std::move(encrypted), tables, *table, attributes) : nullptr;
        });
    }
    return result;
}

} // namespace

bool is_encrypted(const Tree &folder) {
    return folder.find(FILE_LIST) != nullptr;
}

DecryptedFolder decrypt_folder(const Tree &folder, const Klicensee &klicensee, const std::filesystem::path &scratch) {
    const auto stand_in = scratch / "folder";
    DecryptedFolder result;
    try {
        result = read_folder(folder, klicensee, stand_in);
    } catch (const std::exception &e) {
        result = { PfsError::damaged, e.what() };
    }
    std::error_code error;
    std::filesystem::remove_all(stand_in, error);
    return result;
}

} // namespace content
