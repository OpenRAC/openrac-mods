// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The Czech texts of each game, as tools/po.py builds them from po/<game>.po into the library
// (texts_<game>.cpp in the build folder): only the translated ones, in UTF-8 with the tags of
// text.h, keyed as openrac_text is, by PAL v2.00's keys; and the keys of the other discs whose texts
// have other keys there (po/<game>-<disc>.keys, tools/keys.py).
#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace czech {

// What a text's key names: openrac_mod.h's OPENRAC_TEXT_ID, _LINE and _CAPTION (rac1/game.cpp
// checks they agree), here without the SDK so the tests need no host.
inline constexpr std::uint32_t k_text_id = 0u;
inline constexpr std::uint32_t k_text_line = 1u;
inline constexpr std::uint32_t k_text_caption = 2u;

struct Text {
    std::uint32_t kind;  // k_text_id or k_text_line
    std::uint32_t key;   // the id on PAL v2.00, the line's hash, or the level (a flight's caption)
    const char* utf8;
};

std::span<const Text> rac1_texts();

// A disc's key whose text has another key on PAL v2.00 (`ours`), or none there (`none`).
struct DiscKey {
    std::uint32_t kind;
    std::uint32_t theirs;
    std::uint32_t ours;
    bool none;
};

// The keys of `disc` ("pal1", "ntsc") that differ from PAL v2.00's; none for PAL v2.00.
std::span<const DiscKey> rac1_disc_keys(std::string_view disc);

// `texts` keyed as a disc keys them: each text under every key the disc gives it, and none under a
// key the disc gives another text.
std::vector<Text> on_disc(std::span<const Text> texts, std::span<const DiscKey> keys);

}  // namespace czech
