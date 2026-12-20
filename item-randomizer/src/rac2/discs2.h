/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: what the item randomizer reads and writes of the game on each disc (rac2.c), each
 * through relocate_data. NTSC-U v1.01's are rac2-decomp's globals named in the comments; PAL's and
 * USA v2.00's are the same globals at those discs' addresses, as OpenRAC's release tables give them
 * (port/game/rac2-<disc>/host/rac2_addresses.h, release_names.json) and as the discs' own code
 * forms them: Endako's level start (func_L03_003F09C0 and each disc's copy) reads the Swingshot's
 * owned byte and chunk 5's +0x0D at the addresses below, and the vendor's table is the same 16
 * pairs, at its own place on each disc. The clock and chunk 5 are the save tables' own entries
 * (the global table at 0x00256138 on NTSC-U v1.01 and PAL, 0x002560B8 on USA v2.00: chunk 4 and
 * chunk 5's addresses on each). The data is the same on the three discs: item ids, levels,
 * the vendor's table.
 */
#ifndef ITEM_RANDOMIZER_DISCS2_H
#define ITEM_RANDOMIZER_DISCS2_H

#include <stdint.h>
#include <string.h>

/* One disc's places (a row of k_r2_discs). */
typedef struct r2_disc {
    const char* version;  /* openrac_api.version */
    uint32_t owned;       /* u8[56]: g_inventoryOwned, a byte per item (D_001A7AF8) */
    uint32_t new_flag;    /* u8[56]: g_inventoryNewFlag (D_001A7B30) */
    uint32_t stock_table; /* {i32 item, i32 first level}[16], then -2 (D_002403C0) */
    uint32_t progress;    /* chunk 5 of the save, the story's bytes (D_001395B8) */
    uint32_t clock;       /* u8[8]: chunk 4, the clock stamped when the game saves (D_001A7360) */
    /* Since 2.7 (ArchipelagoRAC2's address facts, through each disc's boot moves). */
    uint32_t platinum;    /* u8[]: a byte per platinum bolt picked up (D_0019B278) */
    uint32_t challenges;  /* u8[3][5]: Feltzin's, Hrugis Cloud's, Gorn's challenge wins (D_00139619) */
    uint32_t subid;       /* u8[56]: each weapon's record (D_00139568) */
    uint32_t bolts;       /* i32: the player's bolts (D_001A79F8) */
    uint32_t wupash;      /* u8: the Wupash Nebula's ship section done (D_001A7C01) */
    uint32_t multiplier;  /* u8: the bolt multiplier enabled, as New Game+ has it (D_001A7A0A) */
    /* u8[32]: each kill's reward in percent, by its count: the bolts' two tables, then the
     * experience's (g_bolt_scale_table_a..g_reward_scale_table_b, D_001A8678; the executable has
     * 100, 50, 40, 30, 25, 20, 15, 10 there). Not APRac2's 0x001A8858, its disc offset of the table
     * made a RAM address: that is text ("render setup"). */
    uint32_t kill_scale;
    uint32_t weapon_table;/* the weapon records, 0xE0 each (D_00239BA0); nanotech's below them */
    uint32_t weapon_xp;   /* i32[56]: each weapon's experience (D_00139868) */
    uint32_t ammo;        /* i32[56]: each weapon's ammunition (D_00139688) */
    uint32_t equipped;    /* i32: the weapon in hand (D_001A7398) */
    uint32_t vendor;      /* the vendor menu's state (D_0021F240): its list at +0x140 */
    uint32_t screen;      /* i32: the menu on screen, 5 a vendor's (D_001A8BB0) */
    /* Since 2.7 too: ArchipelagoRAC2's nanotech_boost_table and hypnomatic_part1..3. */
    uint32_t nanotech;    /* u8[10]: a byte per Nanotech Boost picked up (D_001A7A28) */
    uint32_t parts;       /* u8[6]: the parts' bytes at +0, +2 and +5 (D_0013963C) */
    /* ArchipelagoRAC2's clank_disabled: Clank off Ratchet's back, set as a level loads (D_0018C31C). */
    uint32_t clank_off;   /* u8 */
    /* ArchipelagoRAC2's unlocked_planets: a byte per level on the ship's map (D_001A7BC8). */
    uint32_t map;         /* u8[32] */
    /* Barlow's elevator to the Thermanator's area (the inventor's, UpdateBarlowItemVendor): the
     * mobys' per-level flags it clears, in the two tables of collected flags (+0x464 by spawn id;
     * g_bolt_collection_table and its checkpoint, D_00210D40 and D_002119B0, which a level moves),
     * the nibble table (D_0019B4A8, by spawn id / 2 + the map << 10) and the map (D_001A79F0). */
    uint32_t collected_a;
    uint32_t collected_b;
    uint32_t nibbles;
    uint32_t map_index;
    /* i32[28]: the ship's map's planets in the menu's order, the levels MarkLevelAvailable appends
     * (g_menu_entry_ids, D_00139948; rac2-decomp's symbol tables: 0x1399C8 on PAL). */
    uint32_t map_order;
    /* i32: the player's Raritanium, next to the bolts (D_001A79FC, rac2-decomp's g_bolt_count: the
     * vendors' weapon mods' prices are checked against it, and the Raritanium pickup adds 1 to it;
     * PAL's and USA v2.00's from release_names.json). Since 2.7.5. */
    uint32_t raritanium;
} r2_disc;

static const r2_disc k_r2_discs[] = {
    {"ntsc", 0x001A7AF8u, 0x001A7B30u, 0x002403C0u, 0x001395B8u, 0x001A7360u,
     0x0019B278u, 0x00139619u, 0x00139568u, 0x001A79F8u, 0x001A7C01u, 0x001A7A0Au, 0x001A8678u,
     0x00239BA0u, 0x00139868u, 0x00139688u, 0x001A7398u, 0x0021F240u, 0x001A8BB0u,
     0x001A7A28u, 0x0013963Cu, 0x0018C31Cu, 0x001A7BC8u,
     0x00210D40u, 0x002119B0u, 0x0019B4A8u, 0x001A79F0u, 0x00139948u,
     0x001A79FCu},
    {"pal", 0x001A7B80u, 0x001A7BB8u, 0x002403C0u, 0x00139638u, 0x001A73E0u,
     0x0019B2F8u, 0x00139699u, 0x001395E8u, 0x001A7A80u, 0x001A7C89u, 0x001A7A92u, 0x001A8728u,
     0x00239BA0u, 0x001398E8u, 0x00139708u, 0x001A7418u, 0x0021F240u, 0x001A8C60u,
     0x001A7AB0u, 0x001396BCu, 0x0018C39Cu, 0x001A7C50u,
     0x00210D70u, 0x002119E0u, 0x0019B528u, 0x001A7A78u, 0x001399C8u,
     0x001A7A84u},
    {"ntsc2", 0x001A7B00u, 0x001A7B38u, 0x00240340u, 0x001395B8u, 0x001A7360u,
     0x0019B278u, 0x00139619u, 0x00139568u, 0x001A7A00u, 0x001A7C09u, 0x001A7A12u, 0x001A8678u,
     0x00239B20u, 0x00139868u, 0x00139688u, 0x001A7398u, 0x0021F1C0u, 0x001A8BB0u,
     0x001A7A30u, 0x0013963Cu, 0x0018C31Cu, 0x001A7BD0u,
     0x00210CF0u, 0x00211960u, 0x0019B4A8u, 0x001A79F8u, 0x00139948u,
     0x001A7A04u},
};

/* The disc of openrac_api.version, or null. */
static inline const r2_disc* r2_disc_of(const char* version) {
    for (size_t i = 0; version != NULL && i < sizeof k_r2_discs / sizeof k_r2_discs[0]; ++i) {
        if (strcmp(version, k_r2_discs[i].version) == 0) {
            return &k_r2_discs[i];
        }
    }
    return NULL;
}

#endif /* ITEM_RANDOMIZER_DISCS2_H */
