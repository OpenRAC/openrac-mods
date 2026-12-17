/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The skill points as locations of the multiworld: an option of the APWorld, off by default. This
 * mod's own table, not logic.c's: the item randomizer has no way to take an item from them, and its
 * seeds must not move.
 *
 * The game keeps 30 flags (gSkillPoints, D_0013D510 on PAL; item_unlocked, D_0013D408 on NTSC-U).
 * The game sets a flag itself and shows its banner; nothing here changes how one is earned. `flag`
 * is the flag's index, `level` the only level whose code sets it (games/rac1's award sites; the
 * shared overlays test the level). Places are numbered in flag order: the game's text names them,
 * and no build reads that text here.
 *
 * Each skill point asks for what Panda291's RAC1 world's asks (worlds/rac1/logic.py): `hard` all
 * of these, `any` and `any2` at least one of each (0: none). Their skill points are numbered in the
 * same order as the game's flags. Oltanis's Shattered Glass ("the Visibomb Gun, or the Grindboots,
 * Magneboots, Swingshot and a medium-range weapon") asks here for the second way alone, as a rule
 * may ask for too much but not too little.
 */
#ifndef AP_SKILLS_H
#define AP_SKILLS_H

#include <stdint.h>
#include <string.h>

#include "ap_ids.h"
#include "rando.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AP_SKILL_POINT_COUNT 30

typedef struct ap_skill_point {
    const char* name;
    uint8_t flag;
    uint8_t level;
    uint64_t hard;
    uint64_t any;
    uint64_t any2;
} ap_skill_point;

#define AP_SK(i) BIT(ITEM_##i)
#define AP_SK_JUMP (AP_SK(HELI_PACK) | AP_SK(THRUSTER_PACK))
#define AP_SK_LONG (AP_SK(VISIBOMB) | AP_SK(DEVASTATOR))
#define AP_SK_MEDIUM (AP_SK(VISIBOMB) | AP_SK(RYNO) | AP_SK(DEVASTATOR) | AP_SK(BLASTER))
#define AP_SK_SHORT (AP_SK(VISIBOMB) | AP_SK(RYNO) | AP_SK(PYROCITOR) | AP_SK(BLASTER)            \
                     | AP_SK(SUCK_CANNON) | AP_SK(DEVASTATOR) | AP_SK(TESLA_CLAW))
#define AP_SK_ZOOM SPECIAL_BIT(SPECIAL_ZOOMERATOR)

static const ap_skill_point k_ap_skill_points[AP_SKILL_POINT_COUNT] = {
    {"Novalis: skill point", 0x00, LEVEL_NOVALIS, 0, AP_SK_LONG, 0},                // Take Aim
    {"Aridia: skill point 1", 0x01, LEVEL_ARIDIA, AP_SK(SWINGSHOT), 0, 0},          // Swing it!
    {"Aridia: skill point 2", 0x02, LEVEL_ARIDIA, 0, AP_SK_MEDIUM, 0},              // Transported
    {"Kerwan: skill point 1", 0x03, LEVEL_KERWAN, AP_SK(HELI_PACK), 0, 0},          // Strike a pose
    {"Kerwan: skill point 2", 0x04, LEVEL_KERWAN, 0, AP_SK_LONG, 0},                // Blimpy
    {"Kerwan: skill point 3", 0x05, LEVEL_KERWAN, 0,
     AP_SK(VISIBOMB) | AP_SK(RYNO) | AP_SK(DEVASTATOR), 0},                         // Qwarktastic
    {"Eudora: skill point", 0x06, LEVEL_EUDORA, 0, AP_SK_SHORT, 0},                 // Any Ten
    {"Rilgar: skill point 1", 0x07, LEVEL_RILGAR, AP_SK(HOVERBOARD) | AP_SK_ZOOM, AP_SK_JUMP, 0}, // Tricky
    {"Rilgar: skill point 2", 0x08, LEVEL_RILGAR, AP_SK(MORPH_O_RAY), 0, 0},        // Cluck, Cluck
    {"Rilgar: skill point 3", 0x09, LEVEL_RILGAR, AP_SK(HOVERBOARD), AP_SK_JUMP, 0}, // Speedy
    {"Blarg: skill point", 0x0A, LEVEL_BLARG, AP_SK(SWINGSHOT), 0, 0},              // Girl Trouble
    {"Batalia: skill point 1", 0x0B, LEVEL_BATALIA, AP_SK(GRINDBOOTS), 0, 0},       // Jumper
    {"Batalia: skill point 2", 0x0C, LEVEL_BATALIA, AP_SK(MAGNEBOOTS), 0, 0},       // Accuracy Counts
    {"Batalia: skill point 3", 0x0D, LEVEL_BATALIA, AP_SK(SONIC_SUMMONER) | AP_SK(MAGNEBOOTS), 0, 0}, // Eat Lead
    {"Gaspar: skill point 1", 0x0E, LEVEL_GASPAR, 0, AP_SK_MEDIUM,
     AP_SK(VISIBOMB) | AP_SK(SWINGSHOT)},                                           // Destroyed
    {"Gaspar: skill point 2", 0x0F, LEVEL_GASPAR, 0, 0, 0},                          // Gunner
    {"Orxon: skill point 1", 0x10, LEVEL_ORXON, AP_SK(O2_MASK) | AP_SK(HELI_PACK),
     AP_SK(VISIBOMB) | AP_SK(DEVASTATOR) | AP_SK(BLASTER), 0},                       // Sniper
    {"Orxon: skill point 2", 0x11, LEVEL_ORXON,
     AP_SK(O2_MASK) | AP_SK(HELI_PACK) | AP_SK(MAGNEBOOTS) | AP_SK(TAUNTER), 0, 0},  // Hey, Over Here!
    {"Pokitaru: skill point 1", 0x12, LEVEL_POKITARU, AP_SK(VISIBOMB), 0, 0},       // Alien Invasion
    {"Pokitaru: skill point 2", 0x13, LEVEL_POKITARU, 0, 0, 0},                      // Buried Treasure
    {"Hoven: skill point 1", 0x14, LEVEL_HOVEN, 0, 0, 0},                            // Pest Control
    {"Hoven: skill point 2", 0x15, LEVEL_HOVEN, 0, AP_SK_LONG, 0},                   // Whirlybirds
    {"Gemlik: skill point", 0x16, LEVEL_GEMLIK,
     AP_SK(MAGNEBOOTS) | AP_SK(SWINGSHOT) | AP_SK(TRESPASSER) | AP_SK(VISIBOMB), AP_SK_JUMP, 0}, // Sitting Ducks
    {"Oltanis: skill point 1", 0x17, LEVEL_OLTANIS,
     AP_SK(GRINDBOOTS) | AP_SK(MAGNEBOOTS) | AP_SK(SWINGSHOT), AP_SK_MEDIUM, 0},     // Shattered Glass
    {"Oltanis: skill point 2", 0x18, LEVEL_OLTANIS, AP_SK(VISIBOMB), 0, 0},          // Blast Em!
    {"Kalebo III: skill point 1", 0x19, LEVEL_KALEBO, AP_SK(GRINDBOOTS), 0, 0},      // Heavy Traffic
    {"Kalebo III: skill point 2", 0x1A, LEVEL_KALEBO,
     AP_SK(HOVERBOARD) | AP_SK(GRINDBOOTS) | AP_SK(SWINGSHOT) | AP_SK_ZOOM,
     AP_SK_MEDIUM | AP_SK(BOMB_GLOVE), 0},                                           // Magician
    {"Drek's Fleet: skill point 1", 0x1B, LEVEL_FLEET, AP_SK(HOLOGUISE) | AP_SK(SWINGSHOT), 0, 0}, // Sneaky
    {"Drek's Fleet: skill point 2", 0x1C, LEVEL_FLEET, AP_SK(HYDRO_PACK) | AP_SK(O2_MASK), 0, 0}, // Careful Cruise
    {"Veldin (return): skill point", 0x1D, LEVEL_VELDIN2,
     AP_SK(MAGNEBOOTS) | AP_SK(THRUSTER_PACK) | AP_SK(TRESPASSER) | AP_SK(HYDRODISPLACER), 0, 0}, // Going Commando
};

/* The flags' address on a disc (openrac_api.version); 0 for one not known. */
static inline uint32_t ap_skill_flags_address(const char* version) {
    if (strcmp(version, "pal") == 0) {
        return 0x0013D510u;
    }

    return strcmp(version, "ntsc") == 0 ? 0x0013D408u : 0u;
}

/* What a skill point needs: all of `hard`. */
static inline uint64_t ap_skill_hard(const ap_skill_point* s) {
    return s->hard;
}

/* Its id in the multiworld (ap_ids.h). */
static inline int64_t ap_skill_id(const ap_skill_point* s) {
    return ap_skill_location_id(s->level, s->flag);
}

#ifdef __cplusplus
}
#endif

#endif /* AP_SKILLS_H */
