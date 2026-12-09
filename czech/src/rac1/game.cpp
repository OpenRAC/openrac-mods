// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Ratchet & Clank's part of the Czech mod (README.md): the texts go to the port's table
// (openrac_api.text_table), which shows them in the game's messages, help window and travel scenes'
// subtitles; the fonts get the Czech letters (letters.h): their glyph tables once, at load, their
// textures each time a level loads them.
//
// With the developer's dump on instead, nothing is changed: the game's own texts are written to the
// mod's data folder as a template for translators (rac1-<disc>.pot), the help messages when their
// table is loaded and each subtitle line when it is shown. That file holds the player's own disc's
// text and stays on the player's computer.
#include "game.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "discs.h"
#include "letters.h"
#include "text.h"
#include "texts.h"

static_assert(
    czech::k_text_id == OPENRAC_TEXT_ID && czech::k_text_line == OPENRAC_TEXT_LINE
    && czech::k_text_caption == OPENRAC_TEXT_CAPTION
);

namespace {

using czech::rac1::Disc;
using czech::rac1::k_discs;
using openrac::gaddr;

// The mod and the disc's addresses, set by rac1_load.
openrac::Mod* s_mod = nullptr;
const Disc* s_disc = nullptr;

// The texts the port's table points at: kept for the life of the library.
std::vector<std::string> s_bytes;
std::vector<openrac_text> s_table;

// The fonts' own glyph tables, read before the Czech letters went in, and the tables as patched;
// and the hash of each font's painted accent cells (0: not painted yet), to paint a font again only
// when a level reloads it.
std::array<czech::Glyphs, czech::rac1::k_fonts> s_game_glyphs{};
std::array<czech::Glyphs, czech::rac1::k_fonts> s_patched{};
std::array<std::uint32_t, czech::rac1::k_fonts> s_painted{};

// The fonts as last seen (the hash of their texels but the painted cells), how many ticks each has
// stayed so, and the fonts painted before: a level streams its data over the last level's fonts as
// it loads, and paint there would break it. A font is painted once it is one painted before, or
// has not changed for k_settle ticks.
std::array<std::uint32_t, czech::rac1::k_fonts> s_seen{};
std::array<int, czech::rac1::k_fonts> s_still{};
std::vector<std::uint32_t> s_known_fonts;
constexpr int k_settle = 60;

// The dump: every text seen, by its key ("id:523E", "line:89ABCDEF"), and the file it goes to.
std::map<std::string, std::string> s_dumped;
std::filesystem::path s_dump_file;

void find_disc(openrac::Mod& mod) {
    s_disc = nullptr;

    // Each disc the mod knows: the one whose version this is.
    for (const Disc& disc : k_discs) {
        if (mod.version() == disc.version) {
            s_disc = &disc;
        }
    }

    // A disc the mod has no addresses for (the Japanese one: its fonts are another kind).
    if (s_disc == nullptr) {
        throw openrac::Error(
            "czech knows the PAL (v2.00, v1.00) and NTSC-U discs, not " + std::string(mod.version())
        );
    }
}

// ---- The texts ----

// Gives the port the Czech texts, in the game's bytes. A character the fonts cannot print is
// named in the log, once for all.
void give_texts(openrac::Mod& mod) {
    if (!mod.has_text_table()) {
        throw openrac::Error("czech needs OpenRAC with mod interface 1.43 (the game's texts)");
    }

    // Keyed as this disc keys them: the translation's keys are PAL v2.00's.
    const std::vector<czech::Text> texts =
        czech::on_disc(czech::rac1_texts(), czech::rac1_disc_keys(s_disc->version));
    std::string unknown;
    s_bytes.clear();
    s_bytes.reserve(texts.size());
    s_table.clear();
    s_table.reserve(texts.size());

    for (const czech::Text& t : texts) {
        s_bytes.push_back(czech::to_game(t.utf8, &unknown));
    }

    for (std::size_t i = 0; i < texts.size(); ++i) {
        s_table.push_back({texts[i].kind, texts[i].key, s_bytes[i].c_str()});
    }

    if (!unknown.empty()) {
        mod.warn("characters the fonts have no glyph for, shown as '?': " + unknown);
    }

    if (!mod.text_table(s_table.data(), static_cast<int>(s_table.size()))) {
        throw openrac::Error("the port refused the Czech texts");
    }

    mod.info(std::to_string(s_table.size()) + " Czech texts");
}

// ---- The fonts ----

// The `font`'s glyph table's address (0 regular, 1 small, 2 large).
gaddr glyph_table(int font) {
    return s_mod->relocate(s_disc->glyphs[static_cast<std::size_t>(font)]);
}

// Puts the Czech letters into the fonts' glyph tables (the executable's: a level's code prints with
// them too). The game loads its executable after the mod, so a table that is not the patched one
// is the game's own: read it and patch it again.
void patch_tables() {
    const auto memory = s_mod->memory();

    for (std::size_t f = 0; f < czech::rac1::k_fonts; ++f) {
        const gaddr table = glyph_table(static_cast<int>(f));
        const auto now = memory.read<czech::Glyphs>(table);

        if (now == s_patched[f]) {
            continue;
        }

        s_game_glyphs[f] = now;
        s_patched[f] = czech::patch_glyphs(now);
        memory.write(table, s_patched[f]);
        s_painted[f] = 0;
    }
}

// FNV-1a of the accent cells the mod paints in a font: which state the font is in.
std::uint32_t accent_hash(const czech::Glyphs& glyphs, const std::uint8_t* texels) {
    std::uint32_t hash = 2166136261u;

    // The grave's and the circumflex's cells, small and capital (letters.cpp paints them).
    for (const std::size_t code : {0xC5u, 0xC6u, 0xC1u, 0xC2u}) {
        const czech::Glyph& cell = glyphs[code];

        for (int y = 0; y < czech::k_cell; ++y) {
            for (int x = 0; x < czech::k_cell; ++x) {
                hash = (hash ^ texels[(cell.v + y) * czech::k_font_width + cell.u + x]) * 16777619u;
            }
        }
    }

    return hash;
}

// FNV-1a of a font's texels but the cells letters.cpp paints: which font it is.
std::uint32_t font_hash(const czech::Glyphs& glyphs, const std::uint8_t* texels) {
    std::uint32_t hash = 2166136261u;

    for (int y = 0; y < czech::k_font_height; ++y) {
        for (int x = 0; x < czech::k_font_width; ++x) {
            bool painted = false;

            for (const std::size_t code : {0xC5u, 0xC6u, 0xC1u, 0xC2u}) {
                const czech::Glyph& cell = glyphs[code];
                painted = painted
                          || (x >= cell.u && x < cell.u + czech::k_cell && y >= cell.v
                              && y < cell.v + czech::k_cell);
            }

            if (!painted) {
                hash = (hash ^ texels[y * czech::k_font_width + x]) * 16777619u;
            }
        }
    }

    return hash;
}

// Each tick: the fonts a level loaded get the háček and the kroužek painted in.
void paint_fonts() {
    using namespace czech::rac1;
    patch_tables();

    const auto memory = s_mod->memory();
    const std::uint32_t bank = memory.read<std::uint32_t>(s_mod->relocate(s_disc->effect_bank));
    const gaddr records = s_mod->relocate(s_disc->effect_table);

    // No level's effects loaded yet.
    if (bank == 0 || bank >= k_ram) {
        return;
    }

    for (int f = 0; f < k_fonts; ++f) {
        // Effect textures 1, 2 and 3 are the fonts; the title's menus have no third.
        const gaddr record = records + k_effect_record * static_cast<std::uint32_t>(f + 1);
        const auto texel_offset = memory.read<std::uint16_t>(record + k_effect_texels);
        const auto palette_offset = memory.read<std::uint16_t>(record + k_effect_palette);
        const std::uint32_t texels = bank + texel_offset * k_quadword;
        const std::uint32_t palette = bank + palette_offset * k_quadword;
        const std::uint32_t font_bytes = czech::k_font_width * czech::k_font_height;

        // Not loaded, or not where a font can be.
        if ((texel_offset == 0 && palette_offset == 0) || texels + font_bytes > k_ram
            || palette + k_palette_bytes > k_ram) {
            continue;
        }

        auto* pixels = &memory.ref<std::uint8_t>(texels);
        const czech::Glyphs& game = s_game_glyphs[static_cast<std::size_t>(f)];

        // Painted already: the level has not loaded it again.
        if (s_painted[f] != 0 && accent_hash(game, pixels) == s_painted[f]) {
            continue;
        }

        // Not a font yet: a level's data on its way in, or a font just loaded.
        const std::uint32_t font = font_hash(game, pixels);
        s_still[f] = font == s_seen[f] ? s_still[f] + 1 : 0;
        s_seen[f] = font;
        const bool known =
            std::find(s_known_fonts.begin(), s_known_fonts.end(), font) != s_known_fonts.end();

        if (!known && s_still[f] < k_settle) {
            continue;
        }

        // A font with no circumflex to paint from is left as it is, and not tried again until a
        // level loads it anew.
        if (czech::paint_accents(game, pixels, &memory.ref<std::uint8_t>(palette)) && !known) {
            s_known_fonts.push_back(font);
        }

        s_painted[f] = accent_hash(game, pixels);
    }
}

// ---- The developer's dump ----

// A PO string: quotes, backslashes and newlines escaped.
std::string po_string(const std::string& text) {
    std::string out = "\"";

    for (const char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (c == '\n') {
            out += "\\n";
        } else {
            out += c;
        }
    }

    return out + "\"";
}

// Writes every text seen so far, in key order.
void write_dump() {
    std::ofstream out(s_dump_file, std::ios::trunc);
    out << "# Ratchet & Clank (" << s_disc->version << "): the texts of the player's own disc,\n"
        << "# written by the czech mod's developer dump. Keep it to yourself: it is the game's.\n"
        << "msgid \"\"\nmsgstr \"\"\n\"Content-Type: text/plain; charset=UTF-8\\n\"\n";

    for (const auto& [key, text] : s_dumped) {
        out << "\nmsgctxt " << po_string(key) << "\nmsgid " << po_string(text) << "\nmsgstr \"\"\n";
    }
}

// The game's text at `address`, up to its 0 (at most a mod text's 1,023 bytes).
std::string game_text(gaddr address) {
    const auto memory = s_mod->memory();
    std::string text;

    // Nothing at an address outside memory: a table read as a level loads over it.
    for (gaddr at = address; at != 0 && at < czech::rac1::k_ram && text.size() < 1023; ++at) {
        const auto byte = memory.read<char>(at);

        if (byte == 0) {
            break;
        }

        text += byte;
    }

    return text;
}

// The key of a text: "id:523E" (four digits at least) or "line:89ABCDEF".
char* hex_key(const char* kind, std::uint32_t value, char (&out)[24]) {
    std::snprintf(out, sizeof out, "%s:%0*X", kind, kind[0] == 'i' ? 4 : 8, value);
    return out;
}

// Each tick: the help messages in use and the subtitles showing, those not seen before.
void dump_texts() {
    using namespace czech::rac1;
    const auto memory = s_mod->memory();
    const std::size_t before = s_dumped.size();
    char key[24];

    // The help messages: the table in use, in the language the game is set to.
    const auto help = memory.read<std::uint32_t>(s_mod->relocate(s_disc->help_msgs));
    const auto count =
        memory.read<std::int32_t>(s_mod->relocate(s_disc->help_state) + k_help_count);

    for (std::int32_t i = 0; help != 0 && help < k_ram && i < count; ++i) {
        const gaddr entry = help + static_cast<std::uint32_t>(i) * k_help_entry;
        const auto id = memory.read<std::uint32_t>(entry + k_help_id);
        s_dumped.try_emplace(
            hex_key("id", id, key),
            czech::from_game(game_text(memory.read<std::uint32_t>(entry + k_help_text)))
        );
    }

    // The subtitles of the scene playing, keyed by their first language's text.
    const auto subs =
        memory.read<std::uint32_t>(s_mod->relocate(s_disc->sequence) + k_sequence_subs);

    for (gaddr line = subs; subs != 0 && line + k_sub_line <= k_ram
                            && memory.read<std::int16_t>(line) >= 0 && line - subs < k_sub_list_max;
         line += k_sub_line) {
        const std::string text =
            game_text(subs + memory.read<std::int16_t>(line + k_sub_first_text));
        s_dumped.try_emplace(
            hex_key("line", openrac::Mod::text_line_key(text), key), czech::from_game(text)
        );
    }

    if (s_dumped.size() != before) {
        write_dump();
    }
}

void start_dump(openrac::Mod& mod) {
    const std::string folder = mod.data_dir();

    if (folder.empty()) {
        throw openrac::Error("the developer's dump needs a data folder (OpenRAC 1.11 or newer)");
    }

    s_dumped.clear();
    s_dump_file = std::filesystem::path(folder) / ("rac1-" + std::string(s_disc->version) + ".pot");
    mod.info("writing the game's texts to " + s_dump_file.string());
    mod.on_frame([] { dump_texts(); });
}

}  // namespace

// The rac1 part's entry (game.h).
void rac1_load(openrac::Mod& mod) {
    s_mod = &mod;
    find_disc(mod);

    // The developer's dump: the game's own texts, nothing changed.
    if (mod.setting<bool>("dump")) {
        start_dump(mod);
        return;
    }

    give_texts(mod);
    s_patched = {};
    s_painted = {};
    s_seen = {};
    s_still = {};
    s_known_fonts.clear();
    mod.on_frame([] { paint_fonts(); });
}
