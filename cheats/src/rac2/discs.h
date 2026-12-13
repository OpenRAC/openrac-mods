// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// What the cheats mod uses of Going Commando's memory on each disc OpenRAC plays
// (games/rac2/game.json "versions": ntsc = USA v1.01, pal = PAL, ntsc2 = USA v2.00 Greatest Hits).
// None of these are guessed: they are the same globals the other rac2 mods in this repository use,
// from rac2-decomp and OpenRAC's per-release address tables:
//   hero, max_health, weapon_table   difficulty-mod/src/rac2/discs.h
//   ammo, owned, slot                ammo-max/src/buy_all_rac2.cpp, item-randomizer/src/rac2/discs2.h
//   exp                              ng-plus-plus/src/discs.h (g_weaponXp)
//   velocity                        OpenRAC's own port/game/rac2/host/play.c (HERO_VELOCITY)
// The fields of what they point at are the same on the three discs.
#pragma once

#include <cstdint>

namespace cheats::rac2 {

struct Disc {
    // openrac_api.version
    const char* version;

    // The executable's (below the level programs: relocate_data leaves them as they are).

    // The hero record (D_00189E20 on NTSC-U): +0x24CC his health, s32; +0x22B4 his vehicle mode.
    std::uint32_t hero;
    // The ammo of each item id, s32 (g_weaponAmmo).
    std::uint32_t ammo;
    // The experience of each item id, s32, << 5 (g_weaponXp): what the game's own level-up check
    // compares (>> 5) against the weapon table row's experience goal (kRowExpGoal in the row ng++
    // reads; this mod does not read the row, only the raw value, to multiply a tick's gain).
    std::uint32_t exp;
    // A byte per item id, non-zero when owned (g_inventoryOwned).
    std::uint32_t owned;
    // A byte per item id: the weapon table's record its current version uses (a Mega weapon has
    // its own record, with its own max ammo).
    std::uint32_t slot;
    // The max health, s32 (g_maxHealth).
    std::uint32_t max_health;

    // Level 0's program's, through relocate_level_data(0, ...): the weapon table the game reads
    // (and the difficulty mod rewrites), 0xE0 bytes a record, +0x8E the max ammo (u16).
    std::uint32_t weapon_table;
};

inline constexpr Disc kDiscs[] = {
    // version  hero         ammo         exp          owned        slot         max_health   weapon_table
    {"ntsc", 0x00189E20u, 0x00139688u, 0x00139868u, 0x001A7AF8u, 0x00139568u, 0x001A7A00u, 0x00262570u},
    {"pal", 0x00189EA0u, 0x00139708u, 0x001398E8u, 0x001A7B80u, 0x001395E8u, 0x001A7A88u, 0x00262570u},
    {"ntsc2", 0x00189E20u, 0x00139688u, 0x00139868u, 0x001A7B00u, 0x00139568u, 0x001A7A08u, 0x002624F0u},
};

// The hero record's fields.
inline constexpr std::uint32_t kHeroHealth = 0x24CCu;
inline constexpr std::uint32_t kHeroVehicleMode = 0x22B4u;
// His target ground speed, f32 (rac2.player.approach_speed's own comment; difficulty-mod's
// src/rac2/discs.h names it too): what Hero_ApproachSpeed eases his actual speed toward each tick.
inline constexpr std::uint32_t kHeroTargetSpeed = 0x1B0u;
// His own velocity, f32[3] (x, y, z; z up), a tick's move (OpenRAC's own port source:
// port/game/rac2/host/play.c, "HERO_VELOCITY (HERO + 0x160u)", "UpdateHeroMotion's velocity").
// Hero_Update runs the whole tick's physics on it (gravity while airborne, a jump's own rise);
// nothing here reads the row, only the raw value.
inline constexpr std::uint32_t kHeroVelocity = 0x160u;

// Item ids with an owned byte (0..55), and the weapon table's records (119).
inline constexpr std::uint32_t kItems = 56u;
inline constexpr std::uint32_t kRows = 119u;
inline constexpr std::uint32_t kRowSize = 0xE0u;
inline constexpr std::uint32_t kRowMaxAmmo = 0x8Eu;
// A row's next version, s16, 0 at the last (ng-plus-plus's kRowNext): followed until 0 reaches a
// weapon's last row, a Mega weapon's own, regardless of how many rows that takes.
inline constexpr std::uint32_t kRowNext = 0x4Au;

// A hit request's damage, f32 (Moby_PostHit's; ng-plus-plus's kHitDamage).
inline constexpr std::uint32_t kHitDamage = 0x1Cu;

}  // namespace cheats::rac2
