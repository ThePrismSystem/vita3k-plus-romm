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

#include <miniz.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <list>
#include <map>
#include <mutex>

namespace content {

namespace {

constexpr size_t WINDOW = TINFL_LZ_DICT_SIZE;
constexpr size_t CHUNK = 2 * WINDOW;
constexpr size_t CHUNKS_KEPT = 8;
constexpr uint64_t POINT_EVERY = 4 * 1024 * 1024;
constexpr size_t INPUT_SIZE = 64 * 1024;

// Everything that decompressing needs to go on from here
struct Position {
    tinfl_decompressor decoder;
    std::array<uint8_t, WINDOW> window;
    uint64_t in = 0;
    uint64_t out = 0;
};

} // namespace

class InflateIndex {
public:
    void add(const Position &position) {
        const std::lock_guard<std::mutex> lock(mutex);
        if (!points.contains(position.out))
            points.emplace(position.out, std::make_shared<Position>(position));
    }

    // The last one that isn't behind out
    std::shared_ptr<const Position> before(uint64_t out) const {
        const std::lock_guard<std::mutex> lock(mutex);
        const auto next = points.upper_bound(out);
        return next == points.begin() ? nullptr : std::prev(next)->second;
    }

private:
    mutable std::mutex mutex;
    std::map<uint64_t, std::shared_ptr<const Position>> points;
};

std::shared_ptr<InflateIndex> make_inflate_index() {
    return std::make_shared<InflateIndex>();
}

namespace {

class InflatedFile final : public File {
public:
    InflatedFile(FilePtr packed, uint64_t length, std::shared_ptr<InflateIndex> index)
        : packed(std::move(packed))
        , length(length)
        , index(std::move(index)) {
        tinfl_init(&current.decoder);
    }

    uint64_t size() const override { return length; }

    size_t read(uint64_t offset, void *data, size_t count) override {
        if (offset >= length)
            return 0;
        count = std::min<uint64_t>(count, length - offset);
        const std::lock_guard<std::mutex> lock(mutex);
        size_t done = 0;
        while (done < count) {
            const auto &chunk = chunk_at((offset + done) / CHUNK);
            const size_t start = (offset + done) % CHUNK;
            if (start >= chunk.size())
                break;
            const size_t part = std::min(count - done, chunk.size() - start);
            std::memcpy(static_cast<uint8_t *>(data) + done, chunk.data() + start, part);
            done += part;
        }
        return done;
    }

private:
    static constexpr uint64_t UNFINISHED = ~0ull;

    struct Chunk {
        uint64_t number;
        std::vector<uint8_t> data;
    };

    const std::vector<uint8_t> &chunk_at(uint64_t number) {
        const auto kept = std::ranges::find(chunks, number, &Chunk::number);
        if (kept != chunks.end()) {
            chunks.splice(chunks.begin(), chunks, kept);
            return chunks.front().data;
        }

        const uint64_t start = number * CHUNK;
        go_to(start);
        Chunk chunk{ number };
        chunk.data.reserve(std::min<uint64_t>(CHUNK, length - start));
        while (chunk.data.size() < CHUNK && current.out < length) {
            const size_t count = next_window();
            if (count == 0)
                break;
            chunk.data.insert(chunk.data.end(), current.window.begin(), current.window.begin() + count);
        }
        if (failed)
            chunk.number = UNFINISHED; // the next read tries again
        if (chunks.size() == CHUNKS_KEPT)
            chunks.pop_back();
        chunks.push_front(std::move(chunk));
        return chunks.front().data;
    }

    void go_to(uint64_t out) {
        const auto point = index->before(out);
        if (current.out > out || failed || (point && point->out > current.out)) {
            if (point) {
                current = *point;
            } else {
                current.in = current.out = 0;
                tinfl_init(&current.decoder);
            }
            failed = false;
        }
        while (current.out < out && next_window() != 0) {
        }
    }

    // Decompresses the next 32 KiB into the window. Returns less at the end, and nothing after an error.
    size_t next_window() {
        if (failed)
            return 0;
        size_t filled = 0;
        while (filled < WINDOW && current.out < length) {
            if (current.in < input_start || current.in >= input_start + input.size())
                fill_input();
            const size_t used = current.in - input_start;
            size_t in_size = input.size() - used;
            size_t out_size = WINDOW - filled;
            const bool more = input_start + input.size() < packed->size();
            const auto status = tinfl_decompress(&current.decoder, input.data() + used, &in_size, current.window.data(),
                current.window.data() + filled, &out_size, more ? TINFL_FLAG_HAS_MORE_INPUT : 0);
            current.in += in_size;
            current.out += out_size;
            filled += out_size;
            if (status < TINFL_STATUS_DONE || (in_size == 0 && out_size == 0) || (status == TINFL_STATUS_DONE && current.out < length)) {
                failed = true;
                return 0;
            }
        }
        if (filled == WINDOW && current.out % POINT_EVERY == 0)
            index->add(current);
        return filled;
    }

    void fill_input() {
        input_start = current.in;
        input.resize(INPUT_SIZE);
        input.resize(packed->read(input_start, input.data(), input.size()));
    }

    const FilePtr packed;
    const uint64_t length;
    const std::shared_ptr<InflateIndex> index;

    std::mutex mutex;
    Position current;
    bool failed = false;
    std::vector<uint8_t> input;
    uint64_t input_start = 0;
    std::list<Chunk> chunks; // the last used one first
};

} // namespace

FilePtr make_inflated_file(FilePtr packed, uint64_t size, std::shared_ptr<InflateIndex> index) {
    return std::make_shared<InflatedFile>(std::move(packed), size, std::move(index));
}

} // namespace content
