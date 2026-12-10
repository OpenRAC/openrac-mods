// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The Czech letters in the game's fonts (README.md). No game memory and no host, so the tests run
// it alone (tests/letters_test.cpp).
//
// FontPrint draws a byte c of 0x80..0xA7 as glyph c, then glyph c + 0x40 at its own place over it
// (its `adv` the offset across, its `top` down): the game's accented letters, a vowel and an accent.
// The Czech letters take these codes. á é í ó ú (and their capitals), ö ü Ö Ü keep the game's; the
// others become their base letter (glyph c a copy of the plain letter's) with an accent over it:
//
//   ý Ý                the game's acute
//   č ě ň ř š ž and    a háček: the game's circumflex turned upside down, in its own rows, painted
//   Č Ď Ě Ň Ř Š Ť Ž    in the cell of the grave accent (no Czech letter has one)
//   ů Ů                a kroužek: the circumflex's upper half and that half upside down, a small
//                      hollow diamond of the font's own texels, painted in the circumflex's cell
//                      (no Czech letter has one)
//   ď ť                the font's apostrophe after the letter, as Czech prints them
//
// Painting only moves the font's own texels (palette indices) about, so the colours stay the
// game's and the port's distance field of the font takes the new cells as it takes the old.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace czech {

// What is drawn over a Czech letter's base.
enum class Accent : std::uint8_t {
    Acute,
    Caron,
    Ring,
    Apostrophe
};

// A Czech letter the game has no glyph for: its base (a letter the font has), its accent and the
// code it takes.
struct Letter {
    char32_t letter;
    char base;
    Accent accent;
    std::uint8_t code;
};

inline constexpr std::array<Letter, 20> k_letters = {{
    {U'ý', 'y', Accent::Acute, 0x85},      {U'Ý', 'Y', Accent::Acute, 0x81},
    {U'č', 'c', Accent::Caron, 0x86},      {U'Č', 'C', Accent::Caron, 0x82},
    {U'ď', 'd', Accent::Apostrophe, 0x87}, {U'Ď', 'D', Accent::Caron, 0x83},
    {U'ě', 'e', Accent::Caron, 0x8D},      {U'Ě', 'E', Accent::Caron, 0x89},
    {U'ň', 'n', Accent::Caron, 0x8E},      {U'Ň', 'N', Accent::Caron, 0x8A},
    {U'ř', 'r', Accent::Caron, 0x8F},      {U'Ř', 'R', Accent::Caron, 0x8B},
    {U'š', 's', Accent::Caron, 0x95},      {U'Š', 'S', Accent::Caron, 0x91},
    {U'ť', 't', Accent::Apostrophe, 0x96}, {U'Ť', 'T', Accent::Caron, 0x92},
    {U'ů', 'u', Accent::Ring, 0x97},       {U'Ů', 'U', Accent::Ring, 0x93},
    {U'ž', 'z', Accent::Caron, 0x9D},      {U'Ž', 'Z', Accent::Caron, 0x99},
}};

// The game's code of `letter` with the Czech letters in: the Czech ones (k_letters), the game's
// own the mod keeps (á é í ó ú ö ü, their capitals, ñ ç ß ¡ ¿), -1 for none.
int letter_code(char32_t letter);

// A glyph of a font's table: its 16 x 16 cell's corner in the font, its top, and its advance (for
// an accent: its offset across the letter).
struct Glyph {
    std::uint8_t u;
    std::uint8_t v;
    std::int8_t top;
    std::int8_t adv;

    bool operator==(const Glyph&) const = default;
};

// The entries of a font's table: one per byte.
inline constexpr std::size_t k_glyphs = 232;
using Glyphs = std::array<Glyph, k_glyphs>;

// A font's texture: texels of 8 bits, one palette of 256 32-bit colours (alpha its fourth byte,
// 0x80 opaque) in the GS's CSM1 order.
inline constexpr int k_font_width = 256;
inline constexpr int k_font_height = 128;
inline constexpr int k_cell = 16;

// The table `game` (the font's own, unchanged) with the Czech letters in.
Glyphs patch_glyphs(const Glyphs& game);

// Paints the háček over the grave accent's cells and the kroužek over the circumflex's, of a
// capital and of a small letter, in the font `texels` (k_font_width x k_font_height) whose table is
// `game` (unchanged). False, nothing painted, when the font has no circumflex to take them from.
bool paint_accents(const Glyphs& game, std::uint8_t* texels, const std::uint8_t* palette);

}  // namespace czech
