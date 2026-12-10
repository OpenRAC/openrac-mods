// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The Czech letters in the game's fonts (letters.h).
#include "letters.h"

#include <algorithm>

namespace czech {

namespace {

// The game's letters the mod keeps, at the game's codes (text.cpp's k_disc_letters).
struct Kept {
    char32_t letter;
    std::uint8_t code;
};

constexpr std::array<Kept, 19> k_kept = {{
    {U'Á', 0x80}, {U'á', 0x84}, {U'É', 0x88}, {U'é', 0x8C}, {U'Í', 0x90},
    {U'í', 0x94}, {U'Ó', 0x98}, {U'Ö', 0x9B}, {U'ó', 0x9C}, {U'ö', 0x9F},
    {U'Ú', 0xA0}, {U'Ü', 0xA3}, {U'ú', 0xA4}, {U'ü', 0xA7}, {U'Ñ', 0xA8},
    {U'ñ', 0xA9}, {U'Ç', 0xAA}, {U'ß', 0xAC}, {U'¿', 0xAF},
}};

// How far over the accented letters' second glyph is.
constexpr std::size_t k_accent = 0x40;

// The game's accents over a, and A: their glyph is the letter's code + k_accent. The first code of
// each: Á 0x80 (the capitals' acute, grave and circumflex follow), á 0x84.
constexpr std::uint8_t k_capital_a = 0x80;
constexpr std::uint8_t k_small_a = 0x84;
constexpr std::uint8_t k_acute = 0;
constexpr std::uint8_t k_grave = 1;
constexpr std::uint8_t k_circumflex = 2;

// The apostrophe after ď and ť: its offset back from the letter's advance, and the advance it
// adds, as a share of its own advance.
constexpr int k_apostrophe_back = 1;

bool is_capital(char c) {
    return c >= 'A' && c <= 'Z';
}

// The game's accent `which` (k_acute ...) over the a of the letter's case.
const Glyph& accent_over_a(const Glyphs& game, char base, std::uint8_t which) {
    const std::uint8_t a = is_capital(base) ? k_capital_a : k_small_a;
    return game[a + which + k_accent];
}

// The same accent's glyph, moved across from over the a to over `base`: half the difference of
// their advances.
Glyph accent_over(const Glyphs& game, char base, const Glyph& accent) {
    const char a = is_capital(base) ? 'A' : 'a';
    Glyph moved = accent;
    const int across =
        accent.adv
        + (game[static_cast<unsigned char>(base)].adv - game[static_cast<unsigned char>(a)].adv)
              / 2;
    moved.adv = static_cast<std::int8_t>(across);
    return moved;
}

// Whether a texel is drawn: its palette colour's alpha. The GS reads an 8-bit texel's palette
// in CSM1 order: within each 32 entries the second and third groups of 8 trade places.
bool opaque(const std::uint8_t* palette, std::uint8_t texel) {
    const unsigned entry = (texel & 0xE7u) | ((texel & 0x08u) << 1) | ((texel & 0x10u) >> 1);
    return palette[entry * 4 + 3] != 0;
}

// The rows of the cell at (u, v) that have a texel drawn, first and last; false for none.
bool drawn_rows(
    const std::uint8_t* texels, const std::uint8_t* palette, int u, int v, int& first, int& last
) {
    first = k_cell;
    last = -1;

    for (int y = 0; y < k_cell; ++y) {
        for (int x = 0; x < k_cell; ++x) {
            if (opaque(palette, texels[(v + y) * k_font_width + u + x])) {
                first = std::min(first, y);
                last = std::max(last, y);
            }
        }
    }

    return last >= 0;
}

// Paints one case's háček (in `grave`'s cell) and kroužek (in `circumflex`'s) from its circumflex.
bool paint_case(
    const Glyph& circumflex, const Glyph& grave, std::uint8_t* texels, const std::uint8_t* palette
) {
    int first = 0;
    int last = 0;

    if (!drawn_rows(texels, palette, circumflex.u, circumflex.v, first, last)) {
        return false;
    }

    // The circumflex, and the háček: the circumflex turned upside down within its own rows, so it
    // sits where the circumflex sits.
    std::array<std::uint8_t, k_cell * k_cell> hat{};
    std::array<std::uint8_t, k_cell * k_cell> caron{};

    for (int y = 0; y < k_cell; ++y) {
        for (int x = 0; x < k_cell; ++x) {
            hat[y * k_cell + x] = texels[(circumflex.v + y) * k_font_width + circumflex.u + x];
        }
    }

    caron = hat;

    for (int y = first; y <= last; ++y) {
        for (int x = 0; x < k_cell; ++x) {
            caron[y * k_cell + x] = hat[(first + last - y) * k_cell + x];
        }
    }

    // The kroužek: in the circumflex's rows, its upper half and that half again upside down, a
    // small hollow diamond. (The ^ and the v drawn over each other cross as an x; the ^ down to
    // its foot makes a ring too wide to close.)
    std::array<std::uint8_t, k_cell * k_cell> ring = hat;
    const int height = last - first + 1;
    const int half = (height + 1) / 2;

    for (int i = 0; i < height; ++i) {
        const int row = first + (i < half ? i : height - 1 - i);

        for (int x = 0; x < k_cell; ++x) {
            ring[(first + i) * k_cell + x] = hat[row * k_cell + x];
        }
    }

    for (int y = 0; y < k_cell; ++y) {
        for (int x = 0; x < k_cell; ++x) {
            texels[(grave.v + y) * k_font_width + grave.u + x] = caron[y * k_cell + x];
            texels[(circumflex.v + y) * k_font_width + circumflex.u + x] = ring[y * k_cell + x];
        }
    }

    return true;
}

}  // namespace

int letter_code(char32_t letter) {
    for (const Letter& l : k_letters) {
        if (l.letter == letter) {
            return l.code;
        }
    }

    for (const Kept& k : k_kept) {
        if (k.letter == letter) {
            return k.code;
        }
    }

    // ¡: the game's own, past the accented letters.
    return letter == U'¡' ? 0xAE : -1;
}

Glyphs patch_glyphs(const Glyphs& game) {
    Glyphs out = game;

    for (const Letter& l : k_letters) {
        const auto base = static_cast<unsigned char>(l.base);
        Glyph& letter = out[l.code];
        Glyph& over = out[l.code + k_accent];
        letter = game[base];

        switch (l.accent) {
            case Accent::Acute:
                over = accent_over(game, l.base, accent_over_a(game, l.base, k_acute));
                break;
            case Accent::Caron: {
                // The háček's cell is the grave accent's, at the circumflex's height.
                Glyph caron = accent_over_a(game, l.base, k_circumflex);
                const Glyph& grave = accent_over_a(game, l.base, k_grave);
                caron.u = grave.u;
                caron.v = grave.v;
                over = accent_over(game, l.base, caron);
                break;
            }
            case Accent::Ring:
                over = accent_over(game, l.base, accent_over_a(game, l.base, k_circumflex));
                break;
            case Accent::Apostrophe: {
                // The apostrophe after the letter, which grows to hold it.
                const Glyph& apostrophe = game[static_cast<unsigned char>('\'')];
                over = apostrophe;
                over.adv = static_cast<std::int8_t>(game[base].adv - k_apostrophe_back);
                letter.adv = static_cast<std::int8_t>(game[base].adv + apostrophe.adv / 2);
                break;
            }
        }
    }

    return out;
}

bool paint_accents(const Glyphs& game, std::uint8_t* texels, const std::uint8_t* palette) {
    // Each case's circumflex and grave; a case whose cells are the other's is painted once.
    const Glyph& small_circumflex = game[k_small_a + k_circumflex + k_accent];
    const Glyph& small_grave = game[k_small_a + k_grave + k_accent];
    const Glyph& capital_circumflex = game[k_capital_a + k_circumflex + k_accent];
    const Glyph& capital_grave = game[k_capital_a + k_grave + k_accent];

    const bool shared =
        capital_circumflex.u == small_circumflex.u && capital_circumflex.v == small_circumflex.v;

    // Both cases' circumflexes are read before either is painted over.
    std::array<std::uint8_t, k_font_width * k_font_height> before{};
    std::copy(texels, texels + before.size(), before.begin());

    if (!paint_case(small_circumflex, small_grave, texels, palette)) {
        return false;
    }

    if (!shared) {
        std::array<std::uint8_t, k_font_width * k_font_height> capital = before;

        if (!paint_case(capital_circumflex, capital_grave, capital.data(), palette)) {
            std::copy(before.begin(), before.end(), texels);
            return false;
        }

        for (const Glyph* cell : {&capital_circumflex, &capital_grave}) {
            for (int y = 0; y < k_cell; ++y) {
                const int row = (cell->v + y) * k_font_width + cell->u;
                std::copy(capital.begin() + row, capital.begin() + row + k_cell, texels + row);
            }
        }
    }

    return true;
}

}  // namespace czech
