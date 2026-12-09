// SPDX-License-Identifier: GPL-3.0-or-later
// Every translated text built into the library (po/rac1.po, through tools/po.py): each key once,
// every character one the fonts can print, and each text short enough for the port's table; and the
// texts keyed as another disc keys them (on_disc).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "text.h"
#include "texts.h"

int main() {
    // The most bytes of a text (openrac_api.text_table).
    constexpr std::size_t kTextMax = 1023;
    std::set<std::pair<std::uint32_t, std::uint32_t>> keys;
    int failures = 0;

    for (const czech::Text& t : czech::rac1_texts()) {
        std::string unknown;
        const std::string game = czech::to_game(t.utf8, &unknown);
        const bool fresh = keys.insert({t.kind, t.key}).second;

        if (!unknown.empty() || game.size() > kTextMax || !fresh || game.empty()) {
            std::fprintf(
                stderr,
                "%s:%X: %s%s%s%s\n",
                t.kind == czech::k_text_id ? "id" : "line",
                static_cast<unsigned>(t.key),
                unknown.empty() ? "" : ("characters the fonts lack: " + unknown).c_str(),
                game.size() > kTextMax ? " too long" : "",
                fresh ? "" : " twice",
                game.empty() ? " empty" : ""
            );
            ++failures;
        }
    }

    // Another disc: its 0x10 is PAL v2.00's 0x11 (the shift), its 0x11 PAL v2.00's 0x12, its 0x20 a
    // text PAL v2.00 has none for; a key it does not list (0x12, 0x30) is the same text on both.
    {
        const czech::Text pal[] = {
            {czech::k_text_id, 0x11, "a"},
            {czech::k_text_id, 0x12, "b"},
            {czech::k_text_id, 0x20, "c"},
            {czech::k_text_id, 0x30, "d"},
        };
        const czech::DiscKey disc[] = {
            {czech::k_text_id, 0x10, 0x11, false},
            {czech::k_text_id, 0x11, 0x12, false},
            {czech::k_text_id, 0x20, 0, true},
        };
        const std::vector<czech::Text> out = czech::on_disc(pal, disc);
        auto text_of = [&](std::uint32_t key) -> std::string {
            for (const czech::Text& t : out) {
                if (t.key == key) {
                    return t.utf8;
                }
            }

            return "";
        };

        if (out.size() != 4 || text_of(0x10) != "a" || text_of(0x11) != "b" || text_of(0x12) != "b"
            || text_of(0x20) != "" || text_of(0x30) != "d") {
            std::fprintf(stderr, "on_disc: the texts are not keyed as the disc keys them\n");
            ++failures;
        }
    }

    // Each disc's keys name a translated text or none.
    for (const char* disc : {"pal1", "ntsc"}) {
        if (czech::rac1_disc_keys(disc).empty()) {
            std::fprintf(stderr, "%s: no keys built in\n", disc);
            ++failures;
        }
    }

    std::printf("%zu texts\n", keys.size());
    return failures == 0 ? 0 : 1;
}
