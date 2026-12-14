// SPDX-License-Identifier: GPL-3.0-or-later
// The Czech letters in a font (src/common/letters.h), alone, on a font of the test's own: the
// glyph table's new letters, and the háček and the kroužek painted from the circumflex.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "letters.h"

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (0)

namespace {

constexpr std::uint8_t kClear = 0;
constexpr std::uint8_t kInk = 7;

// A glyph table of 16-texel cells, 16 to a row and 8 rows (bytes 128 apart share one), each its
// top 1 and its advance 10; the accents (code + 0x40) an offset of 3 and a top of -2.
czech::Glyphs table() {
    czech::Glyphs glyphs{};

    for (std::size_t c = 0; c < glyphs.size(); ++c) {
        glyphs[c] =
            {static_cast<std::uint8_t>((c % 16) * 16),
             static_cast<std::uint8_t>((c / 16 % 8) * 16),
             1,
             10};
    }

    for (std::size_t c = 0xC0; c <= 0xE7; ++c) {
        glyphs[c].top = -2;
        glyphs[c].adv = 3;
    }

    glyphs['m'].adv = 14;
    glyphs['\''].adv = 4;
    return glyphs;
}

std::uint8_t at(const std::vector<std::uint8_t>& font, const czech::Glyph& cell, int x, int y) {
    return font[(cell.v + y) * czech::k_font_width + cell.u + x];
}

}  // namespace

int main() {
    const czech::Glyphs game = table();
    const czech::Glyphs out = czech::patch_glyphs(game);

    // A letter is its base's glyph; its accent the game's over a, moved across by half the
    // difference of the letters' advances.
    const czech::Glyph& c_caron = out[0x86];
    CHECK(c_caron.u == game['c'].u && c_caron.v == game['c'].v && c_caron.adv == game['c'].adv);
    CHECK(out[0x86 + 0x40].adv == 3);
    // The háček is in the grave's cell at the circumflex's height.
    CHECK(out[0x86 + 0x40].u == game[0xC5].u && out[0x86 + 0x40].v == game[0xC5].v);
    CHECK(out[0x86 + 0x40].top == game[0xC6].top);
    // The capital's in the capital's.
    CHECK(out[0x82 + 0x40].u == game[0xC1].u && out[0x82 + 0x40].v == game[0xC1].v);
    // ý: the acute's cell; ů: the circumflex's, where the kroužek is painted.
    CHECK(out[0x85 + 0x40].u == game[0xC4].u && out[0x85 + 0x40].v == game[0xC4].v);
    CHECK(out[0x97 + 0x40].u == game[0xC6].u && out[0x97 + 0x40].v == game[0xC6].v);
    // ď: the apostrophe after the d, which grows to hold it.
    CHECK(out[0x87 + 0x40].u == game['\''].u && out[0x87 + 0x40].adv == game['d'].adv - 1);
    CHECK(out[0x87].adv == game['d'].adv + game['\''].adv / 2);
    // The kept letters are the game's.
    CHECK(
        out[0x84].u == game[0x84].u && out[0xC4].u == game[0xC4].u && out[0xA7].u == game[0xA7].u
    );

    // A font with a circumflex in the small one's cell: a ^ in rows 4 to 6.
    std::vector<std::uint8_t> font(czech::k_font_width * czech::k_font_height, kClear);
    std::array<std::uint8_t, 1024> palette{};
    palette[kInk * 4 + 3] = 0x80;
    const czech::Glyph& circumflex = game[0xC6];
    const czech::Glyph& grave = game[0xC5];
    auto put = [&](const czech::Glyph& cell, int x, int y) {
        font[(cell.v + y) * czech::k_font_width + cell.u + x] = kInk;
    };
    put(circumflex, 7, 4);
    put(circumflex, 6, 5);
    put(circumflex, 8, 5);
    put(circumflex, 5, 6);
    put(circumflex, 9, 6);

    // No circumflex in the capitals' cell: nothing is painted.
    {
        std::vector<std::uint8_t> copy = font;
        CHECK(!czech::paint_accents(game, copy.data(), palette.data()));
        CHECK(copy == font);
    }

    // The capitals' circumflex too: both cases are painted.
    const czech::Glyph& capital = game[0xC2];
    put(capital, 7, 1);
    put(capital, 6, 2);
    put(capital, 8, 2);
    CHECK(czech::paint_accents(game, font.data(), palette.data()));

    // The háček: the ^ upside down in the same rows, a v.
    CHECK(
        at(font, grave, 7, 6) == kInk && at(font, grave, 5, 4) == kInk
        && at(font, grave, 9, 4) == kInk
    );
    CHECK(at(font, grave, 7, 4) == kClear && at(font, grave, 5, 6) == kClear);
    // The kroužek: the ^'s upper half and that half upside down in the same rows, a hollow
    // diamond.
    CHECK(at(font, circumflex, 7, 4) == kInk && at(font, circumflex, 7, 6) == kInk);
    CHECK(at(font, circumflex, 6, 5) == kInk && at(font, circumflex, 8, 5) == kInk);
    CHECK(at(font, circumflex, 7, 5) == kClear && at(font, circumflex, 5, 6) == kClear);
    // The capitals' háček in their grave's cell.
    CHECK(at(font, game[0xC1], 7, 2) == kInk && at(font, game[0xC1], 7, 1) == kClear);

    return 0;
}
