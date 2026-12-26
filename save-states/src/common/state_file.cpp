// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Reads and writes a slot's file (state_file.h).
#include "state_file.h"

#include <cstring>
#include <fstream>
#include <system_error>

#include "lz.h"

namespace states {
namespace {

constexpr char kMagic[8] = {'O', 'R', 'S', 'T', 'A', 'T', 'E', '\0'};
constexpr std::uint32_t kVersion = 1;

// More than any snapshot: a damaged size must not ask for all of the memory.
constexpr std::uint64_t kMaxRaw = 512ull * 1024 * 1024;

// The file's head, its bytes as they lie in memory: every machine the port runs on has them so. A change of it moves kVersion on.
struct Head {
    char magic[8];
    std::uint32_t version;
    std::int32_t level;
    std::uint32_t format;
    std::uint32_t reserved;
    char game[16];
    char disc[16];
    char planet[64];
    std::int64_t time;
    std::uint64_t raw_size;
    std::uint64_t packed_size;
    std::uint64_t checksum;
};

// Copies `text` into a field of the head, cut to fit.
template <std::size_t N>
void put_text(char (&field)[N], const std::string& text) {
    text.copy(field, N - 1);
}

// Returns the text of a field of the head.
template <std::size_t N>
std::string get_text(const char (&field)[N]) {
    std::size_t length = 0;

    // Up to its end, or the field's.
    while (length < N && field[length] != '\0') {
        ++length;
    }

    return std::string(field, length);
}

// Returns a checksum (FNV-1a over 8 bytes at a time) of `bytes`.
std::uint64_t checksum(const std::vector<std::uint8_t>& bytes) {
    std::uint64_t sum = 14695981039346656037ull;

    // Eight bytes at a time, the last ones filled up with zeros.
    for (std::size_t at = 0; at < bytes.size(); at += 8) {
        std::uint64_t word = 0;
        const std::size_t left = bytes.size() - at;

        std::memcpy(&word, bytes.data() + at, left < 8 ? left : 8);
        sum = (sum ^ word) * 1099511628211ull;
        sum ^= sum >> 32;
    }

    return sum;
}

// Reads the head of `in`; false when it is not a state's.
bool read_head(std::istream& in, Head& head, StateInfo& info) {
    in.read(reinterpret_cast<char*>(&head), sizeof head);

    // Not a state, or one of another version of the mod.
    if (!in || std::memcmp(head.magic, kMagic, sizeof kMagic) != 0 || head.version != kVersion) {
        return false;
    }

    info.game = get_text(head.game);
    info.disc = get_text(head.disc);
    info.planet = get_text(head.planet);
    info.level = head.level;
    info.time = head.time;
    info.format = head.format;
    return true;
}

}  // namespace

std::string write_state(
    const std::filesystem::path& file, const StateInfo& info, const std::vector<std::uint8_t>& raw
) {
    const std::vector<std::uint8_t> packed = compress(raw.data(), raw.size());
    Head head{};

    std::memcpy(head.magic, kMagic, sizeof kMagic);
    head.version = kVersion;
    head.level = info.level;
    put_text(head.game, info.game);
    put_text(head.disc, info.disc);
    put_text(head.planet, info.planet);
    head.time = info.time;
    head.format = info.format;
    head.raw_size = raw.size();
    head.packed_size = packed.size();
    head.checksum = checksum(packed);

    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);

    std::filesystem::path part = file;
    part += ".part";

    // Closed before it takes the state's name.
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);

        out.write(reinterpret_cast<const char*>(&head), sizeof head);
        out.write(
            reinterpret_cast<const char*>(packed.data()),
            static_cast<std::streamsize>(packed.size())
        );
        out.close();

        // No folder, no right, or no room.
        if (!out) {
            std::filesystem::remove(part, error);
            return "the file could not be written";
        }
    }

    std::filesystem::rename(part, file, error);

    // The old state stays.
    if (error) {
        const std::string why = error.message();

        std::filesystem::remove(part, error);
        return why;
    }

    return {};
}

bool read_info(const std::filesystem::path& file, StateInfo& info) {
    std::ifstream in(file, std::ios::binary);
    Head head{};

    return in && read_head(in, head, info);
}

std::string read_state(
    const std::filesystem::path& file, StateInfo& info, std::vector<std::uint8_t>& raw
) {
    std::ifstream in(file, std::ios::binary);

    // An empty slot.
    if (!in) {
        return "the slot is empty";
    }

    Head head{};
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(file, error);

    // Not a state, or its sizes are not the file's.
    if (error || !read_head(in, head, info) || head.raw_size > kMaxRaw
        || size != sizeof head + head.packed_size) {
        return "the file is damaged";
    }

    std::vector<std::uint8_t> packed(static_cast<std::size_t>(head.packed_size));

    in.read(reinterpret_cast<char*>(packed.data()), static_cast<std::streamsize>(packed.size()));
    raw.resize(static_cast<std::size_t>(head.raw_size));

    // Bytes that are not the ones written.
    if (!in || checksum(packed) != head.checksum
        || !expand(packed.data(), packed.size(), raw.data(), raw.size())) {
        return "the file is damaged";
    }

    return {};
}

}  // namespace states
