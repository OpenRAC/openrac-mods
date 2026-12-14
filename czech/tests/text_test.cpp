// SPDX-License-Identifier: GPL-3.0-or-later
// The Czech mod's text codec (src/common/text.h), alone: the Czech letters at their codes, the
// game's letters it keeps, the tags both ways, the typography the font lacks, and what it cannot
// print.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "letters.h"
#include "text.h"

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (0)

int main() {
    using czech::from_game;
    using czech::to_game;

    // ASCII as it is; the Czech letters at their codes, the game's kept ones at the game's.
    CHECK(to_game("Bolts 500") == "Bolts 500");
    CHECK(to_game("č") == "\x86" && to_game("Ž") == "\x99" && to_game("ů") == "\x97");
    CHECK(to_game("á") == "\x84" && to_game("Ú") == "\xA0" && to_game("ü") == "\xA7");
    CHECK(to_game("Příliš žluťoučký kůň") == "P\x8F\x94li\x95 \x9Dlu\x96ou\x86k\x85 k\x97\x8E");

    // Every Czech letter has its own code, in the game's accented range, none a kept letter's.
    for (const czech::Letter& l : czech::k_letters) {
        CHECK(czech::letter_code(l.letter) == l.code);
        CHECK(l.code >= 0x80 && l.code <= 0xA7);

        for (const czech::Letter& other : czech::k_letters) {
            CHECK(&other == &l || other.code != l.code);
        }
    }

    CHECK(czech::letter_code(U'á') == 0x84 && czech::letter_code(U'¡') == 0xAE);
    CHECK(czech::letter_code(U'à') == -1 && czech::letter_code(U'ł') == -1);

    // Tags: the buttons by name, any other byte by its value; a tag the codec does not know is
    // kept as text.
    CHECK(to_game("[CROSS] Jump") == "\x10 Jump");
    CHECK(
        to_game("{0C}Clank{08}")
        == "\x0C"
           "Clank\x08"
    );
    CHECK(to_game("[R3][L1]") == "\x19\x14");
    CHECK(to_game("[JUMP] {zz} {00}") == "[JUMP] {zz} {00}");

    // The font has no Czech quotes, dashes or ellipsis: plain ASCII for them.
    CHECK(to_game("„Ahoj“ – no…") == "\"Ahoj\" - no...");
    CHECK(to_game("a b") == "a b");

    // What it cannot print: '?', and named.
    std::string unknown;
    CHECK(to_game("łza ŵ", &unknown) == "?za ?" && unknown == "łŵ");

    // The game's bytes as a translator reads them, and back.
    CHECK(
        from_game(
            "\x10 to jump, \x0C"
            "Clank\x08"
        )
        == "[CROSS] to jump, {0C}Clank{08}"
    );
    CHECK(from_game("caf\x8C \x85 \xAE") == "café à ¡");
    CHECK(from_game("\x01\xB0") == "{01}{B0}");
    const std::string game = "\x13 Fire \x0B"
                             "Bomb Glove\x08 \x01";
    CHECK(to_game(from_game(game)) == game);

    return 0;
}
