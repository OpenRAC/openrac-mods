/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The item randomizer's settings (openrac-mod.json's "settings") into its rando_settings, apart
 * from the port so that a test can check them (tests/settings_test.c).
 */
#ifndef ITEM_RANDOMIZER_CONFIG_H
#define ITEM_RANDOMIZER_CONFIG_H

#include "rando.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The manifest's settings, as the launcher wrote them. */
typedef struct rando_options {
    const char* seed;       /* "seed": a code, a word, or blank */
    int weapons;            /* "shuffle_weapons" */
    int gadgets;            /* "shuffle_gadgets" */
    int gold_bolts;         /* "shuffle_gold_bolts" */
    int planets;            /* "shuffle_infobots" */
    int vendor;             /* "shuffle_vendor" */
    int keep_start;         /* the start kept when starting_weapons names no choice */
    const char* difficulty; /* "difficulty": relaxed, standard, expert */
    int gold_weapons;       /* RAC1 launcher switch: shuffled gold cases and upgrades */
    int npc_infobots;       /* RAC1 new seeds: NPC coordinates follow Shuffle Infobots */
    int items;              /* "shuffle_items": every Items-menu entry */
    int random_start;
    /* "starting_weapons": vanilla, shuffled, non_broken, unrestricted; null or another word
     * leaves keep_start as it is */
    const char* starting_weapons;
    int gold_progression; /* "gold_bolt_progression": gold bolts may hold what the way on needs */
    /* Panda291's RAC1 options; 0 or null in each is what the item randomizer did before them. */
    int keep_packs;   /* not "shuffle_packs" */
    int keep_helmets; /* not "shuffle_helmets" */
    int keep_boots;   /* not "shuffle_boots" */
    int skill_points; /* "shuffle_skill_points" */
    const char* vendor_logic;        /* "vendor_logic": no_bolt_logic, all_bolts, only_metal_detector */
    const char* progressive_weapons; /* "progressive_weapons": normal, vanilla, progressive */
    const char* progressive_packs;   /* "progressive_packs": vanilla, progressive,
                                      * progressive_reversed, progressive_random */
    const char* progressive_nanotech; /* "progressive_nanotech": as progressive_packs */
    int gold_pack;    /* "pack_size_gold_bolts": 1..40 */
} rando_options;

/* Where the seed came from. */
enum {
    SEED_FROM_CODE = 1,       /* a code: its settings, the others ignored */
    SEED_FROM_WORD = 2,       /* a word: its hash, with the settings */
    SEED_FROM_REMEMBERED = 3, /* blank: the seed rolled for an earlier blank start (seed.txt) */
    SEED_FROM_NEW = 4,        /* blank and none remembered: `fresh`, to be remembered */
};

/* The settings the options give. remembered: seed.txt's text, or null; fresh: a new random seed
 * for a blank seed with none remembered. Returns SEED_FROM_*. */
int rando_settings_of(
    const rando_options* o, const char* remembered, uint64_t fresh, rando_settings* s
);

#ifdef __cplusplus
}
#endif

#endif /* ITEM_RANDOMIZER_CONFIG_H */
