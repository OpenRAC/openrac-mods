// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// A small, fast compressor for a state's bytes: mostly game memory, with long runs of zeros. The
// output is an LZ4 block (tokens, literals, 16-bit offsets), so any LZ4 tool can read it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace states {

// Returns `size` bytes at `data`, compressed.
std::vector<std::uint8_t> compress(const std::uint8_t* data, std::size_t size);

// Expands `packed` into exactly `size` bytes at `out`. False for bytes compress() did not make or
// another size; `out` then holds a part.
bool expand(
    const std::uint8_t* packed, std::size_t packed_size, std::uint8_t* out, std::size_t size
);

}  // namespace states
