// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The Czech mod's texts (README.md) as translators write them and as the game prints them. No
// game memory and no host, so the tests run it alone (tests/text_test.cpp).
//
// A translator writes UTF-8 with tags for the game's control bytes:
//
//   [CROSS] [CIRCLE] [SQUARE] [TRIANGLE] [L1] [L2] [R1] [R2] [L3] [R3]   a pad button's icon
//   {08} ... {0F}                                                         a colour (0x08 the text's own)
//   {01} ...                                                              any other byte (not 0)
//
// The game prints a byte below 0x80 as ASCII and 0x80..0xA7 as a letter with an accent over it:
// its base glyph, then glyph code + 0x40 on top (FontPrint). The Czech letters take those codes
// (letters.h); the game's own accented letters that Czech does not need give theirs up.
#pragma once

#include <string>
#include <string_view>

namespace czech {

// The game's bytes of `utf8`. A character the game cannot print becomes '?', and is added to
// `unknown` (UTF-8) when it is given; so is a tag the codec does not know, kept as it is.
std::string to_game(std::string_view utf8, std::string* unknown = nullptr);

// The text of the game's bytes `game` as a translator reads it: tags for the control bytes, and
// for 0x80..0xA7 the letters the disc's own text means by them (á à â ä ..., not the Czech ones).
std::string from_game(std::string_view game);

}  // namespace czech
