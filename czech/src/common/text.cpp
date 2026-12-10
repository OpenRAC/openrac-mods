// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The Czech mod's text codec (text.h).
#include "text.h"

#include <array>
#include <cstdint>
#include <cstdio>

#include "letters.h"

namespace czech {

namespace {

// The pad buttons' tags, by their byte (OPENRAC_UI_CROSS ... OPENRAC_UI_RIGHT_STICK).
constexpr std::array<std::string_view, 10> k_buttons = {
    "CROSS",
    "CIRCLE",
    "TRIANGLE",
    "SQUARE",
    "L1",
    "R1",
    "L2",
    "R2",
    "L3",
    "R3",
};
constexpr unsigned char k_first_button = 0x10;

// The letters the disc's own text means by 0x80..0xAF (OpenRAC's port/game/common/options_menu.cpp,
// game_text): each vowel's acute, grave, circumflex and diaeresis from 0x80 (the capitals) and 0x84
// (the small), for a, e, i, o and u in turn; then Ñ ñ Ç ç ß, a gap, ¡ ¿. Empty: none.
constexpr std::array<std::string_view, 0x30> k_disc_letters = {
    "Á", "À", "Â", "Ä", "á", "à", "â", "ä", "É", "È", "Ê", "Ë", "é", "è", "ê", "ë",
    "Í", "Ì", "Î", "Ï", "í", "ì", "î", "ï", "Ó", "Ò", "Ô", "Ö", "ó", "ò", "ô", "ö",
    "Ú", "Ù", "Û", "Ü", "ú", "ù", "û", "ü", "Ñ", "ñ", "Ç", "ç", "ß", "",  "¡", "¿",
};
constexpr unsigned char k_first_letter = 0x80;

// Characters the font has no glyph for, written as ASCII it has: Czech quotes, dashes, the
// ellipsis and the no-break space.
struct Plain {
    char32_t character;
    std::string_view ascii;
};

constexpr std::array<Plain, 9> k_plain = {{
    {U'„', "\""},
    {U'“', "\""},
    {U'”', "\""},
    {U'‚', "'"},
    {U'‘', "'"},
    {U'’', "'"},
    {U'–', "-"},
    {U'—', "-"},
    {U'…', "..."},
}};
constexpr char32_t k_no_break_space = U' ';

// The next character of `utf8` from `at` (moved past it); U+FFFD for a byte that starts none.
char32_t next_character(std::string_view utf8, std::size_t& at) {
    const auto lead = static_cast<unsigned char>(utf8[at]);
    const int more = lead < 0x80           ? 0
                     : (lead >> 5) == 0x6  ? 1
                     : (lead >> 4) == 0xE  ? 2
                     : (lead >> 3) == 0x1E ? 3
                                           : -1;

    if (more < 0 || at + static_cast<std::size_t>(more) >= utf8.size()) {
        ++at;
        return more == 0 ? lead : U'�';
    }

    char32_t c = more == 0 ? lead : lead & (0x3Fu >> more);

    for (int i = 1; i <= more; ++i) {
        c = (c << 6) | (static_cast<unsigned char>(utf8[at + static_cast<std::size_t>(i)]) & 0x3Fu);
    }

    at += static_cast<std::size_t>(more) + 1;
    return c;
}

void append_utf8(std::string& out, char32_t c) {
    if (c < 0x80) {
        out += static_cast<char>(c);
    } else if (c < 0x800) {
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
        out += static_cast<char>(0xE0 | (c >> 12));
        out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
}

// The byte of the tag `name` (a button's "CROSS", or a byte's "0C": any but 0), or -1 for none.
int tag_byte(std::string_view name, bool braces) {
    if (braces) {
        // Two upper-case hex digits, as from_game writes them.
        if (name.size() != 2) {
            return -1;
        }

        int value = 0;

        for (const char digit : name) {
            const int nibble = digit >= '0' && digit <= '9'   ? digit - '0'
                               : digit >= 'A' && digit <= 'F' ? digit - 'A' + 10
                                                              : -1;

            if (nibble < 0) {
                return -1;
            }

            value = value * 16 + nibble;
        }

        if (value == 0) {
            return -1;
        }

        return value;
    }

    for (std::size_t i = 0; i < k_buttons.size(); ++i) {
        if (k_buttons[i] == name) {
            return k_first_button + static_cast<int>(i);
        }
    }

    return -1;
}

}  // namespace

std::string to_game(std::string_view utf8, std::string* unknown) {
    std::string out;
    out.reserve(utf8.size());

    for (std::size_t at = 0; at < utf8.size();) {
        // A tag: [NAME] for a button, {XX} for another control byte.
        const char open = utf8[at];

        if (open == '[' || open == '{') {
            const char close = open == '[' ? ']' : '}';
            const std::size_t end = utf8.find(close, at + 1);

            if (end != std::string_view::npos && end - at <= 10) {
                const std::string_view name = utf8.substr(at + 1, end - at - 1);
                const int byte = tag_byte(name, open == '{');

                if (byte >= 0) {
                    out += static_cast<char>(byte);
                    at = end + 1;
                    continue;
                }
            }
        }

        const char32_t c = next_character(utf8, at);

        if (c < 0x80) {
            out += static_cast<char>(c);
            continue;
        }

        if (c == k_no_break_space) {
            out += ' ';
            continue;
        }

        if (const int code = letter_code(c); code >= 0) {
            out += static_cast<char>(code);
            continue;
        }

        bool plain = false;

        for (const Plain& p : k_plain) {
            if (p.character == c) {
                out += p.ascii;
                plain = true;
                break;
            }
        }

        if (!plain) {
            out += '?';

            if (unknown != nullptr) {
                append_utf8(*unknown, c);
            }
        }
    }

    return out;
}

std::string from_game(std::string_view game) {
    std::string out;
    out.reserve(game.size());

    for (const char ch : game) {
        const auto byte = static_cast<unsigned char>(ch);

        if (byte >= k_first_button && byte < k_first_button + k_buttons.size()) {
            out += '[';
            out += k_buttons[byte - k_first_button];
            out += ']';
        } else if (byte < 0x20) {
            char tag[5];
            std::snprintf(tag, sizeof tag, "{%02X}", byte);
            out += tag;
        } else if (const std::size_t letter = byte - k_first_letter;
                   byte >= k_first_letter && letter < k_disc_letters.size()
                   && !k_disc_letters[letter].empty()) {
            out += k_disc_letters[letter];
        } else if (byte >= 0x80) {
            char tag[5];
            std::snprintf(tag, sizeof tag, "{%02X}", byte);
            out += tag;
        } else {
            out += ch;
        }
    }

    return out;
}

}  // namespace czech
