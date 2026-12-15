/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef GALAXY_LIST_H
#define GALAXY_LIST_H
#include <stdint.h>

/* The ship's destinations, gGalaxyList (PAL D_0013D618, NTSC 0x0013D510): s32[20], the planets in
 * the order they were unlocked; the ship's list ends at the first 0 (Veldin is never one).
 * UnlockPlanet writes a planet at the count of planet flags already set (D_0013DE48, a byte per
 * level), so the list holds exactly the flagged planets. An unlock counted while another planet's
 * flag only looked set (the mod's swaps) writes one place too far: a 0 that ends the ship's list
 * early, and the next unlock overwrites the planet put past it. */
#define GALAXY_LIST_SIZE 20

/* The list made to hold exactly the flagged planets (1 to levels - 1): those it has, in its order,
 * without its 0s, repeats and planets not flagged; then the flagged ones it lacks, by planet. Each
 * planet it lacked is set in lacked[] (levels bytes, when not null). Returns whether the list
 * changed. */
static int galaxy_list_repair(const uint8_t* flags, int levels, int32_t* list, uint8_t* lacked) {
    int32_t out[GALAXY_LIST_SIZE] = {0};
    uint8_t seen[64] = {0};
    int n = 0;

    if (levels > (int)sizeof seen) {
        levels = (int)sizeof seen;
    }
    for (int planet = 0; lacked != 0 && planet < levels; ++planet) {
        lacked[planet] = 0;
    }

    for (int i = 0; i < GALAXY_LIST_SIZE; ++i) {
        const int32_t planet = list[i];
        if (planet > 0 && planet < levels && flags[planet] && !seen[planet]) {
            seen[planet] = 1;
            out[n++] = planet;
        }
    }

    for (int planet = 1; planet < levels && n < GALAXY_LIST_SIZE; ++planet) {
        if (flags[planet] && !seen[planet]) {
            out[n++] = planet;
            if (lacked != 0) {
                lacked[planet] = 1;
            }
        }
    }

    int changed = 0;
    for (int i = 0; i < GALAXY_LIST_SIZE; ++i) {
        changed |= list[i] != out[i];
        list[i] = out[i];
    }
    return changed;
}
#endif
