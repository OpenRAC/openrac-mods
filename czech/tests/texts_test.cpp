// SPDX-License-Identifier: GPL-3.0-or-later
// Every translated text built into the library (po/rac1.po, through tools/po.py): each key once,
// every character one the fonts can print, and each text short enough for the port's table.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <utility>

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

    std::printf("%zu texts\n", keys.size());
    return failures == 0 ? 0 : 1;
}
