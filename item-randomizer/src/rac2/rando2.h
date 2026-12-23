/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: the item randomizer's core (README.md, Going Commando), apart from game memory so
 * that tests can run it: the game's places and what each needs (logic2.c, from locations2.inc,
 * which tools/rac2_logic.py makes from the Archipelago world's rules), and the placement with its
 * solver and spoiler log (solver2.c). Everything is integer arithmetic on fixed tables, so a seed
 * gives the same placement on every system.
 *
 * The item ids are GiveInventoryItem's (func_00288308 on NTSC-U v1.01): the index into the owned
 * bytes at 0x1A7AF8, the launcher's save editor's ids (launcher/core/src/save_edit_rac2.rs). The
 * levels are the game's own numbers (games/rac2 docs/LEVELS.md).
 */
#ifndef RANDO2_H
#define RANDO2_H

#include <stddef.h>
#include <stdint.h>

#include "rando.h"

#ifdef __cplusplus
extern "C" {
#endif

#define R2_ITEM_COUNT 56 /* the owned bytes, 0x1A7AF8..0x1A7B2F */

enum {
    R2_HELI_PACK = 2,
    R2_THRUSTER_PACK = 3,
    R2_HYDRO_PACK = 4,
    R2_MAPPER = 5,
    R2_ARMOR_MAGNETIZER = 7,
    R2_LEVITATOR = 8,
    R2_CLANK_ZAPPER = 9,
    R2_BOMB_GLOVE = 12,
    R2_SWINGSHOT = 13,
    R2_VISIBOMB_GUN = 14,
    R2_SHEEPINATOR = 16,
    R2_DECOY_GLOVE = 17,
    R2_TESLA_CLAW = 18,
    R2_GRAVITY_BOOTS = 19,
    R2_GRINDBOOTS = 20,
    R2_GLIDER = 21,
    R2_CHOPPER = 22,
    R2_PULSE_RIFLE = 23,
    R2_SEEKER_GUN = 24,
    R2_HOVERBOMB_GUN = 25,
    R2_BLITZ_GUN = 26,
    R2_MINIROCKET_TUBE = 27,
    R2_PLASMA_COIL = 28,
    R2_LAVA_GUN = 29,
    R2_LANCER = 30,
    R2_SYNTHENOID = 31,
    R2_SPIDERBOT_GLOVE = 32,
    R2_DYNAMO = 36,
    R2_BOUNCER = 37,
    R2_ELECTROLYZER = 38,
    R2_THERMANATOR = 39,
    R2_MINITURRET_GLOVE = 41,
    R2_GRAVITY_BOMB = 42,
    R2_ZODIAC = 43,
    R2_RYNO_II = 44,
    R2_SHIELD_CHARGER = 45,
    R2_TRACTOR_BEAM = 46,
    R2_QWARK_STATUETTE = 49,
    R2_BOX_BREAKER = 50,
    R2_INFILTRATOR = 51,
    R2_WALLOPER = 53,
    R2_CHARGE_BOOTS = 54,
    R2_HYPNOMATIC = 55,
};

/* The levels the runtime names (the game's numbers). */
enum {
    R2_ARANOS = 0,
    R2_OOZLA = 1,
    R2_MAKTAR = 2,
    R2_ENDAKO = 3,
    R2_BARLOW = 4,
    R2_FELTZIN = 5,
    R2_SIBERIUS = 7,
    R2_TABORA = 8,
    R2_DOBBO = 9,
    R2_HRUGIS = 10,
    R2_JOBA = 11,
    R2_BOLDAN = 13,
    R2_ARANOS_PRISON = 14,
    R2_DAMOSEL = 18,
    R2_GRELBIN = 19,
    R2_YEEDIL = 20,
    R2_SHIP_SHACK = 24,
    R2_JAMMING_ARRAY = 26, /* Maktar Nebula's challenge, a level of its own */
    R2_LEVEL_COUNT = 31,
};

#define R2_BIT(item) ((uint64_t)1 << (item))
#define R2_PLANET(level) ((uint32_t)1 << (level)) /* a planet's coordinates */
/* A need of the Hypnomatic's three parts (APRac2's has_hypnomatic_parts): a bit past the items'. */
#define R2_PARTS R2_BIT(63)
#define R2_PART_COUNT 3
#define R2_NANOTECH_COUNT 10
#define R2_WRENCH_COUNT 2

/* What a place is, and so how it is had (rac2.c) and which setting shuffles it. */
enum {
    R2K_GIVE,      /* an NPC or a pickup: the game calls GiveInventoryItem(key) */
    R2K_DIRECT,    /* Endako writes the owned byte of key itself */
    R2K_FIXED,     /* a trade the mod leaves as the game has it */
    R2K_PLATINUM,  /* a platinum bolt: key its byte in the game's table of them */
    R2K_MEGACORP,  /* the Megacorp vendor's slot for weapon key */
    R2K_GADGETRON, /* the Gadgetron vendor's (Barlow) slot for weapon key */
    R2K_CHALLENGE, /* an extra spaceship challenge: key 0..8 (Feltzin, Hrugis Cloud, Gorn: 1..3) */
    R2K_COORD,     /* the game puts planet key on the ship's map there (rac2.planet.unlock) */
    R2K_NANOTECH,  /* a Nanotech Boost: key its byte in the game's table of them */
    R2K_WRENCH,    /* an OmniWrench upgrade's seller: key 0 Tabora's, 1 Aranos Prison's */
    R2K_PART,      /* a Hypnomatic Part: key 0..2 (Smolg's, Damosel's, Grelbin's) */
    R2K_GOAL,      /* the end of the game */
    R2K_RACE,      /* a hoverbike race after the first: key 0..7 (Barlow's races 2..5, Joba's 2..5) */
    R2K_ARENA,     /* an arena challenge after the story's: key its win count's byte in the story's */
};

/* What a place gives. */
enum {
    R2R_NONE,     /* nothing (the goal) */
    R2R_ITEM,     /* item `value`, through the game's GiveInventoryItem */
    R2R_PLATINUM, /* a platinum bolt: the count the game reads is the platinum bolts had */
    R2R_BOLTS,    /* a bolt pack: a fifth of the player's bolts, at least 10,000 */
    R2R_COORD,    /* planet `value`'s coordinates: it is put on the ship's map */
    R2R_NANOTECH, /* a Nanotech Boost: the game counts the boosts had as rewards */
    R2R_WRENCH,   /* an OmniWrench upgrade: the wrench's next level (10000, then 12000) */
    R2R_PART,     /* a Hypnomatic Part: the Hypnotist counts the parts had as rewards */
};

typedef struct r2_reward {
    uint8_t kind;  /* R2R_* */
    uint8_t value; /* the item id, or the planet */
} r2_reward;

/* A place's flags. */
#define R2F_PRICEY 0x01u    /* a purchase: out of Relaxed's way on */
#define R2F_EXPENSIVE 0x02u /* the RYNO II's and the Zodiac's slots: required items only on Expert */
#define R2F_GOAL 0x04u      /* the end of the game: what every seed must reach */

#define R2_MAX_WAYS 8

typedef struct r2_location {
    const char* name;   /* for the spoiler log: "Oozla: Megacorp Scientist - Tractor Beam" */
    uint8_t kind;       /* R2K_* */
    uint8_t level;      /* the planet it is on */
    uint8_t key;        /* the item, platinum bolt or challenge it is (see R2K_*) */
    r2_reward vanilla;  /* what the game gives there */
    uint8_t flags;      /* R2F_* */
    uint8_t ways;       /* how many of need[] */
    uint64_t need[R2_MAX_WAYS];    /* any one: the items it cannot be had without */
    uint32_t planets[R2_MAX_WAYS]; /* and that way's coordinates (its own planet's) */
} r2_location;

extern const r2_location r2_locations[];
extern const size_t r2_location_count;

/* The items some place needs (every way of every place): the solver places them first. */
uint64_t r2_progression_items(void);
/* The planets whose coordinates some place needs. */
uint32_t r2_progression_planets(void);

const char* r2_item_name(int item);
const char* r2_level_name(int level);
void r2_reward_name(r2_reward r, char* buf, size_t size);

/* The weapons the Starting weapons choices draw from (APRac2's level-1 weapons) and their power. */
typedef struct r2_weapon {
    uint8_t item;
    uint8_t power;
} r2_weapon;
extern const r2_weapon r2_start_weapons[];
extern const size_t r2_start_weapon_count;

/* ---- the settings of Going Commando's seeds (rando_settings.rac2) ---- */

#define R2O_PLATINUM 0x01u             /* Shuffle platinum bolts */
#define R2O_PLATINUM_PROGRESSION 0x02u /* Mandatory items on platinum bolts */
#define R2O_MEGACORP 0x04u             /* Randomize Megacorp Vendor */
#define R2O_GADGETRON 0x08u            /* Randomize Gadgetron Vendor */
#define R2O_CHALLENGES 0x10u           /* Extra Spaceship Challenge Locations */
#define R2O_START_SHIFT 5              /* Starting weapons, two bits: R2_START_* */
#define R2O_START_MASK 0x60u
#define R2O_COORDS 0x80u              /* Shuffle coordinates (a game starts at the Ship Shack) */
#define R2O_RACES 0x100u              /* Extra Hoverbike Race Locations */
#define R2O_ARENAS 0x200u             /* Extra Arena Challenge Locations */
#define R2O_ALL 0x3FFu

enum { R2_START_VANILLA, R2_START_BALANCED, R2_START_NON_BROKEN, R2_START_UNRESTRICTED };

static inline int r2_start_choice(const rando_settings* s) {
    return (s->rac2 & R2O_START_MASK) >> R2O_START_SHIFT;
}

/* ---- the placement (solver2.c) ---- */

#define R2_MAX_LOCATIONS 160

typedef struct r2_plan {
    rando_settings settings;
    uint8_t shuffled[R2_MAX_LOCATIONS]; /* 1: a place the settings shuffle */
    r2_reward reward[R2_MAX_LOCATIONS]; /* what each place gives with this seed */
    uint8_t start[2];                   /* the two starting weapons, a game's from its start */
    uint32_t start_planets;             /* the coordinates a game starts with (R2_PLANET) */
    int attempts;
} r2_plan;

/* Whether place i is shuffled with these settings. */
int r2_location_shuffled(const rando_settings* s, size_t i);
/* Whether place i may hold an item the way on needs with these settings. */
int r2_holds_progression(const rando_settings* s, size_t i);
/* Fills plan for its settings: 0, or -1 when no placement held. */
int r2_solve(const rando_settings* s, r2_plan* plan);
/* A playthrough: 1 when the goal is reached; spheres[i] the sphere place i is had in (-1 never). */
int r2_beatable(const r2_plan* plan, int* spheres);
/* The spoiler log; returns the length it needed. */
size_t r2_spoiler(const r2_plan* plan, const char* mod_version, char* out, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* RANDO2_H */
