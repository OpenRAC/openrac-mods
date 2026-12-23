/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Ratchet & Clank: the item randomizer's core (README.md), apart from game memory so that tests
 * can run it: the game's item locations and what each gives (logic.c), the seed code (seed.c),
 * and the placement with its solver and spoiler log (solver.c). Everything here is integer
 * arithmetic on fixed tables, so a seed gives the same placement on every system.
 *
 * Words used throughout:
 *   location  a place in the game that gives something once: an NPC or a pickup that gives an
 *             item, a slot of the Gadgetron vendor's stock, an infobot, a gold bolt, the starting
 *             Bomb Glove;
 *   reward    what a location gives: an item, a planet's coordinates, or a gold bolt;
 *   checked   a location the player has had; the game keeps that in its own save (logic.c says
 *             where for each kind), so the randomizer keeps nothing of its own in a save.
 */
#ifndef RANDO_H
#define RANDO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- the game's ids (games/rac1: GiveItem's item ids, UnlockPlanet's planet ids) ---- */

#define RANDO_ITEM_COUNT 0x25 /* D_0013D5C8 / D_0013D5F0: a byte per item id */
#define RANDO_PLANET_COUNT 20 /* D_0013DE48: a byte per level */

enum {
    ITEM_HELI_PACK = 0x02,
    ITEM_THRUSTER_PACK = 0x03,
    ITEM_HYDRO_PACK = 0x04,
    ITEM_SONIC_SUMMONER = 0x05,
    ITEM_O2_MASK = 0x06,
    ITEM_PILOTS_HELMET = 0x07,
    ITEM_WRENCH = 0x08,
    ITEM_SUCK_CANNON = 0x09,
    ITEM_BOMB_GLOVE = 0x0A,
    ITEM_DEVASTATOR = 0x0B,
    ITEM_SWINGSHOT = 0x0C,
    ITEM_VISIBOMB = 0x0D,
    ITEM_TAUNTER = 0x0E,
    ITEM_BLASTER = 0x0F,
    ITEM_PYROCITOR = 0x10,
    ITEM_MINE_GLOVE = 0x11,
    ITEM_WALLOPER = 0x12,
    ITEM_TESLA_CLAW = 0x13,
    ITEM_GLOVE_OF_DOOM = 0x14,
    ITEM_MORPH_O_RAY = 0x15,
    ITEM_HYDRODISPLACER = 0x16,
    ITEM_RYNO = 0x17,
    ITEM_DRONE_DEVICE = 0x18,
    ITEM_DECOY_GLOVE = 0x19,
    ITEM_TRESPASSER = 0x1A,
    ITEM_METAL_DETECTOR = 0x1B,
    ITEM_MAGNEBOOTS = 0x1C,
    ITEM_GRINDBOOTS = 0x1D,
    ITEM_HOVERBOARD = 0x1E,
    ITEM_HOLOGUISE = 0x1F,
    ITEM_PDA = 0x20,
    ITEM_MAP_O_MATIC = 0x21,
    ITEM_BOLT_GRABBER = 0x22,
    ITEM_PERSUADER = 0x23,
};

/* Levels, which are also the planets (docs/OVERLAYS.md in games/rac1). */
enum {
    LEVEL_VELDIN = 0,
    LEVEL_NOVALIS,
    LEVEL_ARIDIA,
    LEVEL_KERWAN,
    LEVEL_EUDORA,
    LEVEL_RILGAR,
    LEVEL_BLARG,
    LEVEL_UMBRIS,
    LEVEL_BATALIA,
    LEVEL_GASPAR,
    LEVEL_ORXON,
    LEVEL_POKITARU,
    LEVEL_HOVEN,
    LEVEL_GEMLIK,
    LEVEL_OLTANIS,
    LEVEL_QUARTU,
    LEVEL_KALEBO,
    LEVEL_FLEET,
    LEVEL_VELDIN2,
    LEVEL_COUNT
};

#define BIT(item) ((uint64_t)1 << (item))

const char* rando_item_name(int item);
const char* rando_planet_name(int planet);

/* ---- rewards ---- */

enum {
    REWARD_NONE = 0,
    REWARD_ITEM,
    REWARD_PLANET,
    REWARD_GOLD_BOLT,
    REWARD_GOLD_WEAPON,
    REWARD_SPECIAL,
    REWARD_BOLTS,      /* a bolt pack: the "pack_size_bolts" setting's bolts, given once */
    REWARD_PROGRESSIVE /* the next of a set (RANDO_PROGRESSIVE_PACKS, _NANOTECH, or a weapon's id:
                        * the weapon, then its gold version) */
};

/* A progressive reward's set, when it is not a weapon (whose id is 0x09 and up). */
#define RANDO_PROGRESSIVE_PACKS 0
#define RANDO_PROGRESSIVE_NANOTECH 1

typedef struct rando_reward {
    uint8_t kind;  /* REWARD_* */
    uint8_t value; /* the item id, the planet; a gold bolt's count (0 is 1) */
} rando_reward;

/* ---- locations (logic.c) ---- */

enum {
    LOC_GIVE,      /* an NPC or a pickup: the game calls GiveItem(key), key its own item */
    LOC_VENDOR,    /* the vendor's slot for item key, in the stock from level `level` on */
    LOC_START,     /* the Bomb Glove the game gives at the first level start (key 0x0A) */
    LOC_INFOBOT,   /* an infobot: key its moby's mission slot on `level` */
    LOC_GOLD,      /* a gold bolt: key its slot (0..3) on `level` */
    LOC_FIXED,     /* fixed story rewards (NPC coordinates: the NPC pool) and the goal */
    LOC_SPECIAL,   /* Items-menu rewards with direct native ownership writes (its Archipelago
                    * location ids carry this value) */
    LOC_GOLD_CASE, /* RAC1 only, enabled separately from ordinary vendor slots */
    LOC_SKILL,     /* a skill point: key its flag (D_0013D510 PAL, D_0013D408 NTSC-U); a location
                    * only with the "shuffle_skill_points" setting, its vanilla reward a gold bolt */
};

/* The skill points' rows: the table's last, so that a seed without them places as before. */
#define RANDO_SKILL_POINT_COUNT 30

/* The pools (the settings), each a set of locations whose rewards are shuffled together. */
#define POOL_WEAPONS 0x01u /* the NPCs' and pickups' weapons; the starting Bomb Glove */
#define POOL_GADGETS 0x02u /* the NPCs' and pickups' gadgets */
#define POOL_GOLD 0x04u    /* the gold bolts */
#define POOL_PLANETS 0x08u /* the infobots */
#define POOL_VENDOR 0x10u  /* the vendor's weapons */
#define POOL_ALL 0x1Fu     /* legacy pool mask: keep seed format 2 unchanged */
#define POOL_NPC_INFOBOTS 0x20u
#define POOL_GOLD_WEAPONS 0x40u
#define POOL_ITEMS 0x80u   /* RAC1 Items-menu entries */
#define POOL_EXTENDED_ALL 0xFFu

enum { SPECIAL_ZOOMERATOR, SPECIAL_RARITANIUM, SPECIAL_CODEBOT,
       SPECIAL_PREMIUM_NANOTECH, SPECIAL_ULTRA_NANOTECH, SPECIAL_COUNT };
#define SPECIAL_BIT(i) BIT(37 + (i))
const char* rando_special_name(int item);

/* A location's flags. */
#define LOCF_COSTLY 0x01u /* bought for more bolts than a player has early on */
#define LOCF_GOAL 0x02u   /* beating the game: what every seed must reach */
#define LOCF_PRICEY 0x04u /* a purchase a player saves up for: out of "relaxed"'s progression */

typedef struct rando_location {
    const char* name;     /* for the spoiler log: "Kerwan: Helga" */
    uint8_t kind;         /* LOC_* */
    uint8_t level;        /* where it is (its planet must be unlocked) */
    uint8_t key;          /* LOC_GIVE/VENDOR/START: the item id; INFOBOT: mission; GOLD: slot */
    uint8_t pool;         /* POOL_*, 0 for LOC_FIXED */
    rando_reward vanilla; /* what the game gives there */
    uint16_t step;        /* the order the game's own route reaches it in */
    uint8_t flags;        /* LOCF_* */
    uint64_t hard;        /* items it cannot be had without */
    uint64_t soft;        /* unused: the logic has one level (0 in every row) */
    uint64_t any;         /* at least one of these items, when not 0 */
    uint32_t planets;     /* 1 << level of each other planet it takes */
    uint64_t any2;        /* and at least one of these too, when not 0 */
} rando_location;

extern const rando_location rando_locations[];
extern const size_t rando_location_count;

/* The items that open the way somewhere (the solver places them first, where they can be had). */
extern const uint64_t rando_progression_items;

/* A tutorial message the game asks for right after it gives item. */
typedef struct rando_item_help {
    uint8_t item;
    uint16_t message;
} rando_item_help;

extern const rando_item_help rando_item_helps[];
extern const size_t rando_item_help_count;

/* A word every level's text has on both discs: "Infobot", said with a planet's name. */
#define RANDO_TEXT_INFOBOT 0x4E7C
#define RANDO_TEXT_GOLD_BOLT 0x4E9F

/* The message id of a reward's name, in every level's text; 0 for none. */
int rando_reward_text(rando_reward r);

/* Where a location's checked state is kept by the game (the randomizer's memory of what was had,
 * and what it reads back from a save):
 *   LOC_GIVE, LOC_VENDOR, LOC_START  the item's "obtained" byte (D_0013D5F0[key]): GiveItem sets it,
 *                                    and most of the game's pickups test it before they appear; the
 *                                    randomizer gives the reward's own item without its obtained
 *                                    byte, so that byte stays the location's;
 *   LOC_INFOBOT                      the level's trigger slot (D_0014C150[key + level * 16] = 0xFF:
 *                                    SetLevelTriggerDone, right after the infobot's UnlockPlanet);
 *   LOC_GOLD                         the gold bolt's byte (D_0014BFC0[level * 4 + key]). */

/* ---- settings and the seed code (seed.c) ---- */

enum {
    DIFFICULTY_RELAXED = 0,
    DIFFICULTY_STANDARD = 1,
    DIFFICULTY_EXPERT = 2
};

typedef struct rando_settings {
    uint64_t seed;      /* 40 bits */
    uint8_t pools;      /* POOL_* */
    uint8_t keep_start; /* 1: the starting Bomb Glove stays where it is */
    uint8_t difficulty; /* DIFFICULTY_* */
    uint8_t legacy_items; /* decoded format-2 seeds retain their original gadget pools */
    uint8_t random_start; /* skip the tutorial and choose a logic-safe first planet */
    uint8_t start_weapons; /* RANDO_START_WEAPONS_*: with keep_start, a random starting weapon */
    uint8_t gold_progression; /* gold bolts may hold progression (G: codes); 0: never, as before */
    uint8_t rac2_code;     /* Going Commando: the code has its "C" prefix (rac2's R2O_* below) */
    uint16_t rac2;         /* Going Commando's own settings, R2O_* (rac2/rando2.h) */
    /* Panda291's RAC1 options (the code's X: prefix): 0 in each is what a code without one means */
    uint8_t keep_gadgets;   /* RANDO_KEEP_*: gadget rows left as the game has them (0) */
    uint8_t skill_points;   /* the skill points are locations, with 30 gold bolts more (0) */
    uint8_t vendor_logic;   /* RANDO_VENDOR_LOGIC_* (no bolt logic) */
    uint8_t progressive_weapons; /* RANDO_PROGRESSIVE_WEAPONS_* (normal) */
    uint8_t progressive_packs;   /* RANDO_PROGRESSIVE_ORDER_* (vanilla) */
    uint8_t progressive_nanotech; /* RANDO_PROGRESSIVE_ORDER_* (vanilla) */
    uint8_t gold_pack;      /* gold bolts per gold bolt reward with gold bolts shuffled, 1..40 (0 is 1) */
} rando_settings;

/* The gadget rows "shuffle_packs", "shuffle_helmets" and "shuffle_boots" leave out of the gadgets'
 * shuffle when off. */
#define RANDO_KEEP_PACKS 0x01u   /* the Heli-Pack, Thruster-Pack and Hydro-Pack */
#define RANDO_KEEP_HELMETS 0x02u /* the Sonic Summoner, Pilot's Helmet and O2 Mask */
#define RANDO_KEEP_BOOTS 0x04u   /* the Grindboots and Magneboots */

/* "vendor_logic": how a purchase of 7,500 bolts or more is judged (Panda291's world's). */
enum {
    RANDO_VENDOR_LOGIC_NONE = 0,     /* reaching it is enough */
    RANDO_VENDOR_LOGIC_ALL_BOLTS = 1, /* the Metal Detector and somewhere to dig, or the planets
                                       * open add up to well over the price */
    RANDO_VENDOR_LOGIC_METAL_DETECTOR = 2, /* the Metal Detector and somewhere to dig */
};

/* "progressive_weapons": how a weapon and its gold version are given. */
enum {
    RANDO_PROGRESSIVE_WEAPONS_NORMAL = 0,  /* a gold weapon gives its weapon too */
    RANDO_PROGRESSIVE_WEAPONS_VANILLA = 1, /* a gold weapon is only the upgrade */
    RANDO_PROGRESSIVE_WEAPONS_PROGRESSIVE = 2, /* one progressive reward per weapon, twice */
};

/* "progressive_packs" and "progressive_nanotech": the order a set's progressive rewards give it. */
enum {
    RANDO_PROGRESSIVE_ORDER_VANILLA = 0, /* no progressive rewards */
    RANDO_PROGRESSIVE_ORDER_FORWARD = 1,
    RANDO_PROGRESSIVE_ORDER_REVERSED = 2,
    RANDO_PROGRESSIVE_ORDER_RANDOM = 3,
};

/* The most gold bolts one gold bolt reward gives. */
#define RANDO_GOLD_PACK_MAX 40

/* The settings as the solver plays them: a choice that cannot apply is its plain value (progressive
 * weapons need the gold cases shuffled, gold bolt packs the gold bolts, Random Item a kept start). */
void rando_settings_normalize(rando_settings* s);

/* The "starting_weapons" setting: Vanilla is keep_start 1, Shuffled keep_start 0; the other two
 * keep the start out of the shuffle and give it a weapon drawn from the seed, which takes the
 * Bomb Glove's place: the place that gives that weapon in the game gives the Bomb Glove. */
enum {
    RANDO_START_WEAPONS_NONE = 0,         /* Vanilla or Shuffled, by keep_start */
    RANDO_START_WEAPONS_NON_BROKEN = 1,   /* any normal or gold weapon but the R.Y.N.O. */
    RANDO_START_WEAPONS_UNRESTRICTED = 2, /* any normal or gold weapon */
    RANDO_START_WEAPONS_RANDOM_ITEM = 3,  /* any weapon but the Drone Device, any gold weapon, and
                                           * with the gadgets shuffled any of six gadgets */
};

#define RANDO_SEED_BITS 40
#define RANDO_SEED_MASK ((((uint64_t)1) << RANDO_SEED_BITS) - 1)
#define RANDO_CODE_FORMAT 2
/* Ordinary codes are "XXXX-XXXX-XXXX"; random-start codes add the "R:" prefix, random starting
 * weapons "N:" (Non-Broken) or "U:" (Unrestricted), and gold bolts that may hold progression
 * "G:", in that order: "R:N:G:XXXX-XXXX-XXXX". Going Commando adds "Cxx:" before them. Panda291's
 * RAC1 options, when any differs from what a code before them meant, add "Xxxxx:" after G:. */
#define RANDO_CODE_SIZE 31 /* "Cxx:" + "R:" + "N:" + "G:" + "Xxxxx:" + 14 + NUL */

/* The settings' code: format, difficulty, starting gear, pools, seed and a checksum, 60 bits. */
void rando_encode(const rando_settings* s, char out[RANDO_CODE_SIZE]);
/* 1 and *s when text is a code (case, hyphens and spaces do not matter; I and L read as 1, O as
 * 0); 0 when it is not one, or its checksum or format is wrong. */
int rando_decode(const char* text, rando_settings* s);
/* The seed tag a game started with the code keeps in its save (each game's own unused bytes:
 * README.md, New games only): 64-bit FNV-1a of the code's text folded to 32 bits, never 0 (0 is a
 * save with no tag). */
uint32_t rando_seed_tag(const char* code);
/* A word that is not a code: its seed (64-bit FNV-1a of its bytes, folded to 40 bits). */
uint64_t rando_seed_of_text(const char* text);
/* What the "seed" setting says: a code (its settings win: *s is the code's, returns 2), a word
 * (s->seed its hash, the rest as given, returns 1), or nothing (returns 0, *s unchanged). */
int rando_parse_seed_setting(const char* text, rando_settings* s);
/* The settings' names, for the log and the spoiler: "standard", "relaxed", "expert". */
const char* rando_difficulty_name(int difficulty);
int rando_difficulty_of_name(const char* name); /* -1 for none */

/* ---- the random numbers: SplitMix64, the same on every system ---- */

typedef struct rando_rng {
    uint64_t state;
} rando_rng;

uint64_t rando_next(rando_rng* r);
/* Uniform in 0..n-1 (n > 0), without modulo bias. */
uint32_t rando_below(rando_rng* r, uint32_t n);

/* ---- the placement (solver.c) ---- */

#define RANDO_MAX_LOCATIONS 160

typedef struct rando_plan {
    rando_settings settings;
    uint8_t shuffled[RANDO_MAX_LOCATIONS];    /* 1: in a pool the settings shuffle */
    rando_reward reward[RANDO_MAX_LOCATIONS]; /* what each location gives with this seed */
    int start_level; /* selected first planet, or Veldin for a normal start */
    int attempts;                             /* fills tried before one held */
    rando_reward start_weapon; /* the start's weapon with random starting weapons, else none */
    uint8_t pack_order[3];     /* the packs a progressive pack gives, first to last */
    uint8_t nanotech_order[2]; /* the SPECIAL_* nanotech a progressive nanotech gives */
} rando_plan;

/* The reward a progressive reward gives once `count` of its set have been had (count from 1);
 * REWARD_NONE past the set's end. Any other reward is itself. */
rando_reward rando_progressive_step(const rando_plan* plan, rando_reward r, int count);
/* The progressive set a reward belongs to (RANDO_PROGRESSIVE_PACKS, _NANOTECH, or a weapon's id),
 * or -1: a pack, a nanotech, or a weapon (or gold weapon) with a gold case. */
int rando_progressive_set(rando_reward r);
/* How many rewards a progressive reward's set has. */
int rando_progressive_size(rando_reward r);
/* A gold bolt reward's gold bolts (1 for a plain one). */
static inline int rando_gold_count(rando_reward r) {
    return r.kind == REWARD_GOLD_BOLT ? (r.value ? r.value : 1) : 0;
}

/* Whether a location is shuffled with these settings. */
int rando_location_shuffled(const rando_settings* s, const rando_location* l);
/* The items a location needs: its `hard`, at every difficulty (the difficulties differ only in
 * where progression goes: solver.c). */
uint64_t rando_requirement(int difficulty, size_t location);

/* How many shuffled locations of plan cannot be had even at the end of the game; 0 for a placement
 * with no reward locked behind itself. */
int rando_stranded(const rando_plan* plan);
int rando_start_safe(const rando_plan* plan);

/* Fills plan for its settings. 0 on success; -1 when no placement was found (never, for the
 * tables here: the tests try many seeds of every setting). */
int rando_solve(const rando_settings* s, rando_plan* plan);

/* A playthrough of plan: what can be had, sphere by sphere, from the start. Returns 1 when the
 * goal is reached; spheres[i] is the sphere location i is had in (0 for the start, -1 never),
 * when spheres is not null. */
int rando_beatable(const rando_plan* plan, int* spheres);

/* The reward in words, for the log and the spoiler: "the coordinates of Rilgar", into buf. */
void rando_reward_name(rando_reward r, char* buf, size_t n);

/* The spoiler log: settings, code, where everything is (by planet) and a playthrough. Writes at
 * most size bytes with the terminator; returns the length it needed. */
size_t rando_spoiler(const rando_plan* plan, const char* mod_version, char* out, size_t size);

/* Native infobot trigger for a canonical coordinate source, or -1. */
int rando_infobot_mission(const rando_location* location);

#ifdef __cplusplus
}
#endif

#endif /* RANDO_H */
