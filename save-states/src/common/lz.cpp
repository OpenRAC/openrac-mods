// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The compressor (lz.h): one pass, a hash table of the last place each four bytes were seen.
#include "lz.h"

#include <algorithm>
#include <cstring>

namespace states {
namespace {

constexpr std::size_t kMinMatch = 4;
constexpr std::size_t kMaxOffset = 65535;
constexpr int kHashBits = 14;

// A block ends in literals: the last match starts this far from the end or more.
constexpr std::size_t kTail = 12;
// The last bytes that are always literals.
constexpr std::size_t kLastLiterals = 5;

std::uint32_t read32(const std::uint8_t* at) {
    std::uint32_t value;
    std::memcpy(&value, at, sizeof value);
    return value;
}

std::uint64_t read64(const std::uint8_t* at) {
    std::uint64_t value;
    std::memcpy(&value, at, sizeof value);
    return value;
}

std::size_t hash(std::uint32_t value) {
    return (value * 2654435761u) >> (32 - kHashBits);
}

// Writes the part of a length that does not fit the token's four bits.
void put_length(std::vector<std::uint8_t>& out, std::size_t length) {
    out.insert(out.end(), length / 255, 255);
    out.push_back(static_cast<std::uint8_t>(length % 255));
}

// Writes `literals` bytes at `from`, then a match of `match` bytes `offset` back (none for 0).
void put_sequence(
    std::vector<std::uint8_t>& out,
    const std::uint8_t* from,
    std::size_t literals,
    std::size_t match,
    std::size_t offset
) {
    const std::size_t extra = match == 0 ? 0 : match - kMinMatch;
    const std::size_t high = std::min<std::size_t>(literals, 15);
    const std::size_t low = std::min<std::size_t>(extra, 15);

    out.push_back(static_cast<std::uint8_t>(high << 4 | low));

    // The literals' length goes on after the token.
    if (high == 15) {
        put_length(out, literals - 15);
    }

    out.insert(out.end(), from, from + literals);

    // The block's last sequence has no match.
    if (match == 0) {
        return;
    }

    out.push_back(static_cast<std::uint8_t>(offset));
    out.push_back(static_cast<std::uint8_t>(offset >> 8));

    // The match's length goes on after the offset.
    if (low == 15) {
        put_length(out, extra - 15);
    }
}

// Reads the rest of a length into `length`; false when the bytes end first.
bool get_length(const std::uint8_t*& in, const std::uint8_t* end, std::size_t& length) {
    // Each 255 says that another byte follows.
    while (in < end) {
        const std::uint8_t byte = *in++;

        length += byte;

        // The last byte of the length.
        if (byte != 255) {
            return true;
        }
    }

    return false;
}

}  // namespace

std::vector<std::uint8_t> compress(const std::uint8_t* data, std::size_t size) {
    std::vector<std::uint8_t> out;
    std::vector<std::size_t> seen(std::size_t{1} << kHashBits, SIZE_MAX);
    std::size_t start = 0;
    std::size_t at = 0;

    out.reserve(size / 2 + 64);

    // Each place a match may start.
    while (size > kTail && at < size - kTail) {
        const std::uint32_t four = read32(data + at);
        std::size_t& slot = seen[hash(four)];
        const std::size_t from = slot;

        slot = at;

        // Nothing near enough starts with these bytes: step faster the longer nothing is found.
        if (from == SIZE_MAX || at - from > kMaxOffset || read32(data + from) != four) {
            at += 1 + ((at - start) >> 6);
            continue;
        }

        const std::size_t limit = size - kLastLiterals;
        std::size_t length = kMinMatch;

        // Eight bytes at a time, then one.
        while (at + length + 8 <= limit
               && read64(data + from + length) == read64(data + at + length)) {
            length += 8;
        }

        while (at + length < limit && data[from + length] == data[at + length]) {
            ++length;
        }

        put_sequence(out, data + start, at - start, length, at - from);
        at += length;
        start = at;
    }

    put_sequence(out, data + start, size - start, 0, 0);
    return out;
}

bool expand(
    const std::uint8_t* packed, std::size_t packed_size, std::uint8_t* out, std::size_t size
) {
    const std::uint8_t* in = packed;
    const std::uint8_t* const end = packed + packed_size;
    std::size_t at = 0;

    // Each sequence: literals, then a match.
    while (in < end) {
        const std::uint8_t token = *in++;
        std::size_t literals = token >> 4;

        // A longer run than the token holds.
        if (literals == 15 && !get_length(in, end, literals)) {
            return false;
        }

        // More than there is, or than there is room for.
        if (literals > static_cast<std::size_t>(end - in) || literals > size - at) {
            return false;
        }

        // An empty run has nothing to copy.
        if (literals != 0) {
            std::memcpy(out + at, in, literals);
        }

        in += literals;
        at += literals;

        // The last sequence.
        if (in == end) {
            break;
        }

        // Half an offset.
        if (end - in < 2) {
            return false;
        }

        const std::size_t offset = in[0] | static_cast<std::size_t>(in[1]) << 8;
        std::size_t length = token & 15;

        in += 2;

        // A longer match than the token holds.
        if (length == 15 && !get_length(in, end, length)) {
            return false;
        }

        length += kMinMatch;

        // Before the start, or past the end.
        if (offset == 0 || offset > at || length > size - at) {
            return false;
        }

        // A run of one byte is most of the matches; the others may overlap what they write.
        if (offset == 1) {
            std::memset(out + at, out[at - 1], length);
        } else if (offset >= length) {
            std::memcpy(out + at, out + at - offset, length);
        } else {
            for (std::size_t i = 0; i < length; ++i) {
                out[at + i] = out[at + i - offset];
            }
        }

        at += length;
    }

    return at == size;
}

}  // namespace states
