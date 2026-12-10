// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// What the Czech mod uses of Ratchet & Clank's memory on each disc it knows, all in the executable
// (read through relocate_data). PAL v2.00's are OpenRAC's games/rac1 names; NTSC-U's the NTSC
// decompilation's (games/rac1/ntsc-decomp) or OpenRAC's port/game/rac1-ntsc/host/rac1_version.h;
// PAL v1.00's the version map's pairs from PAL v2.00 (port/tools/versionmap), as in
// port/game/rac1-pal1/host/rac1_version.h.
//
// - The fonts' glyph tables (FontPrint's last argument; the regular, small and large fonts):
//   normal_font_metrics, small_font_metrics, large_font_metrics (src/data/shared/data.c), 232
//   entries of 4 bytes each, read only by the game.
// - The fonts' textures, as the xbox-icons mod finds them (xbox-icons/src/rac1/rac1.c): the effect
//   bank's address (level_texture_payload_address, a word) and the effect texture table, 16 bytes a
//   texture, +8 its texels' and +0xA its palette's offset in quadwords from the bank; fonts 1, 2
//   and 3 are the regular, small and large.
// - For the developer's dump: the help messages in use (help_msgs, a pointer to 16-byte entries:
//   +0 the text's address, +4 its id) and the help window's state (g_help_state, +0x2C the entries'
//   count); the scene playing (render_sequence, +0x4C its subtitles: 16-byte lines, a start time
//   (negative: the end), an end time, and a 16-bit offset to each language's text).
//
// The Japanese disc's three fonts share one table of another layout, so it is not here.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace czech::rac1 {

struct Disc {
    std::string_view version;  // openrac_api.version
    std::array<std::uint32_t, 3> glyphs;
    std::uint32_t effect_bank;
    std::uint32_t effect_table;
    std::uint32_t help_msgs;
    std::uint32_t help_state;
    std::uint32_t sequence;
};

inline constexpr std::array<Disc, 3> k_discs = {{
    {"pal",
     {0x001DF3D0u, 0x001DF770u, 0x001DFB10u},
     0x0015F560u,
     0x0018D540u,
     0x0015F780u,
     0x001997D0u,
     0x0018CC20u},
    {"pal1",
     {0x001DEFD0u, 0x001DF370u, 0x001DF710u},
     0x0015F460u,
     0x0018D3C0u,
     0x0015F680u,
     0x00199650u,
     0x0018CAA0u},
    {"ntsc",
     {0x001DF050u, 0x001DF3F0u, 0x001DF790u},
     0x0015F460u,
     0x0018D440u,
     0x0015F6A0u,
     0x001996D0u,
     0x0018CB20u},
}};

// The fonts a level has: the regular, the small and the large (the title's menus load only the
// first two).
inline constexpr int k_fonts = 3;
// An effect texture's record: its size, and where its texels' and palette's offsets are.
inline constexpr std::uint32_t k_effect_record = 16u;
inline constexpr std::uint32_t k_effect_texels = 0x8u;
inline constexpr std::uint32_t k_effect_palette = 0xAu;
inline constexpr std::uint32_t k_quadword = 16u;
// A palette's size: 256 colours of 4 bytes.
inline constexpr std::uint32_t k_palette_bytes = 1024u;
// The game's memory: 32 MB.
inline constexpr std::uint32_t k_ram = 0x02000000u;

// A help message: its size, and where its text's address and its id are; the help state's count.
inline constexpr std::uint32_t k_help_entry = 16u;
inline constexpr std::uint32_t k_help_text = 0x0u;
inline constexpr std::uint32_t k_help_id = 0x4u;
inline constexpr std::uint32_t k_help_count = 0x2Cu;

// The scene's subtitles, a line's size and its first language's text.
inline constexpr std::uint32_t k_sequence_subs = 0x4Cu;
inline constexpr std::uint32_t k_sub_line = 16u;
// The most lines the dump reads of a list (a scene's have well under a hundred): a list read as a
// level loads over it may have no end.
inline constexpr std::uint32_t k_sub_list_max = 512u * k_sub_line;
inline constexpr std::uint32_t k_sub_first_text = 0x4u;

}  // namespace czech::rac1
