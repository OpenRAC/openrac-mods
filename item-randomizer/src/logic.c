/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Ratchet & Clank: the item randomizer's locations and what each needs (rando.h, README.md).
 *
 * Where each row comes from:
 *   - the locations and what they give, from the decompilation (OpenRAC games/rac1): every call of
 *     GiveItem (func_L00_002618D8) and UnlockPlanet (func_L00_00261848) and the function around it,
 *     the gold bolt's update (GoldBoltUpdate, func_L01_00309078) and the vendor's stock
 *     (VendorStockLevelInit, func_L00_0023DB30);
 *   - which level each is on, the infobots' planets and mission slots, the gold bolts' slots and
 *     the vendor's weapon per level, from the PAL disc's level data read with OpenRAC's own
 *     readers (editor/gameplay.py; the infobot pvars' planet at +4, the gold bolt's slot at +0,
 *     the moby record's mission at +4; D_L00_001C4198 for the vendor). These are the same on
 *     NTSC-U: the levels are the same;
 *   - `step`, the order the game's own route reaches them in: the planets in the order the
 *     game's coordinates open them (each unlock's level), and within a planet the order its NPCs
 *     come in;
 *   - `hard`, `any` and `planets`, what a location cannot be had without, from the game's own words
 *     where it says so (the mission list and the help messages, gameplay's text: "Destroy Blarg
 *     ships for O2 Mask", "You need a Hoverboard to race"; the row's comment gives each), else what
 *     the game's route carries there. A row asks for too much rather than too little: what a row
 *     asks for needlessly only narrows the shuffle, what it leaves out strands a player;
 *   - `soft`, what a place can be done without but play there expects (not "expert").
 *
 * What the mission list says a place costs is not counted: the game's route always has it by then.
 * A slot or an NPC that sells for more than a player has early is LOCF_COSTLY or LOCF_PRICEY.
 *
 * Each gold bolt asks for what reaching it takes, from play (the game does not say). With the
 * gold_bolt_progression setting (G: codes) a gold bolt may hold what the way on needs, but one
 * marked LOCF_NO_PROGRESSION (NOPROG: its hardest corners) only on expert; without it no gold bolt
 * holds what the way on needs, as before, and its reward is still had, late or early.
 *
 * Special Items-menu rewards write their flags directly. menu_items_runtime.inc intercepts
 * those updates and keeps source collection separate from real ownership.
 *
 * Not shuffled, and why:
 *   - the NPCs' planet coordinates (LOC_FIXED rows): they test their own story state, not one the
 *     randomizer can keep apart from the planet's flag; the infobots are the planets' pool;
 *   - the OmniWrench: it is in the game's new-game state, not given by any code;
 *   - the second Trespasser pickup (update_trespasser_pickup, no placed instance) and the O2 Mask's
 *     second route (update_pokitaru_pickup, which writes the bytes itself): the mod's check each
 *     tick (item_randomizer.c) treats either as the location it stands for.
 */
#include "rando.h"
#include "reward_pools.h"

/* ---- names ---- */

/* The items' names for the spoiler log, indexed by the game's item id (games/rac1's GiveItem ids);
 * an id with no entry has none. */
static const char* const k_items[RANDO_ITEM_COUNT] = {
    [ITEM_HELI_PACK] = "Heli-Pack",
    [ITEM_THRUSTER_PACK] = "Thruster-Pack",
    [ITEM_HYDRO_PACK] = "Hydro-Pack",
    [ITEM_SONIC_SUMMONER] = "Sonic Summoner",
    [ITEM_O2_MASK] = "O2 Mask",
    [ITEM_PILOTS_HELMET] = "Pilot's Helmet",
    [ITEM_WRENCH] = "OmniWrench",
    [ITEM_SUCK_CANNON] = "Suck Cannon",
    [ITEM_BOMB_GLOVE] = "Bomb Glove",
    [ITEM_DEVASTATOR] = "Devastator",
    [ITEM_SWINGSHOT] = "Swingshot",
    [ITEM_VISIBOMB] = "Visibomb Gun",
    [ITEM_TAUNTER] = "Taunter",
    [ITEM_BLASTER] = "Blaster",
    [ITEM_PYROCITOR] = "Pyrocitor",
    [ITEM_MINE_GLOVE] = "Mine Glove",
    [ITEM_WALLOPER] = "Walloper",
    [ITEM_TESLA_CLAW] = "Tesla Claw",
    [ITEM_GLOVE_OF_DOOM] = "Glove of Doom",
    [ITEM_MORPH_O_RAY] = "Morph-o-Ray",
    [ITEM_HYDRODISPLACER] = "Hydrodisplacer",
    [ITEM_RYNO] = "R.Y.N.O.",
    [ITEM_DRONE_DEVICE] = "Drone Device",
    [ITEM_DECOY_GLOVE] = "Decoy Glove",
    [ITEM_TRESPASSER] = "Trespasser",
    [ITEM_METAL_DETECTOR] = "Metal Detector",
    [ITEM_MAGNEBOOTS] = "Magneboots",
    [ITEM_GRINDBOOTS] = "Grindboots",
    [ITEM_HOVERBOARD] = "Hoverboard",
    [ITEM_HOLOGUISE] = "Hologuise",
    [ITEM_PDA] = "PDA",
    [ITEM_MAP_O_MATIC] = "Map-o-Matic",
    [ITEM_BOLT_GRABBER] = "Bolt Grabber",
    [ITEM_PERSUADER] = "Persuader",
};

/* The planets' names for the spoiler log, indexed by level (the levels are the planets). */
static const char* const k_planets[LEVEL_COUNT] = {
    "Veldin",  "Novalis", "Aridia",     "Kerwan",       "Eudora",          "Rilgar", "Blarg",
    "Umbris",  "Batalia", "Gaspar",     "Orxon",        "Pokitaru",        "Hoven",  "Gemlik",
    "Oltanis", "Quartu",  "Kalebo III", "Drek's Fleet", "Veldin (return)",
};

/* The item's name, or "an unknown item" for an id outside the table or without a name. */
const char* rando_special_name(int item) {
    static const char* names[SPECIAL_COUNT] = {"Platinum Zoomerator", "Raritanium", "CodeBot",
        "Premium Nanotech", "Ultra Nanotech"};
    return item >= 0 && item < SPECIAL_COUNT ? names[item] : "Unknown item";
}

const char* rando_item_name(int item) {
    return item >= 0 && item < RANDO_ITEM_COUNT && k_items[item] != 0 ? k_items[item]
                                                                      : "an unknown item";
}

/* The planet's name, or "an unknown planet" for a level outside the table. */
const char* rando_planet_name(int planet) {
    return planet >= 0 && planet < LEVEL_COUNT ? k_planets[planet] : "an unknown planet";
}

/* ---- the rows' vocabulary ---- */

/* The items that open the way somewhere: those some row below needs. */
#define HELI BIT(ITEM_HELI_PACK)
#define THRUST BIT(ITEM_THRUSTER_PACK)
#define HYDROPACK BIT(ITEM_HYDRO_PACK)
#define SONIC BIT(ITEM_SONIC_SUMMONER)
#define O2 BIT(ITEM_O2_MASK)
#define HELMET BIT(ITEM_PILOTS_HELMET)
#define SWING BIT(ITEM_SWINGSHOT)
#define HYDRO BIT(ITEM_HYDRODISPLACER)
#define MAGNE BIT(ITEM_MAGNEBOOTS)
#define GRIND BIT(ITEM_GRINDBOOTS)
#define HOVER BIT(ITEM_HOVERBOARD)
#define HOLO BIT(ITEM_HOLOGUISE)
#define TRESP BIT(ITEM_TRESPASSER)
#define DEVAST BIT(ITEM_DEVASTATOR)
#define VISI BIT(ITEM_VISIBOMB)

/* What the levels past Kerwan take to walk: the game's route always has these two there. */
#define WALK (HELI | SWING)

/* The items the solver places first: the union of the ones above. */
const uint64_t rando_progression_items = HELI | THRUST | HYDROPACK | SONIC | O2 | HELMET | SWING
                                         | HYDRO | MAGNE | GRIND | HOVER | HOLO | TRESP | DEVAST
                                         | VISI;

/* Items only gold bolts ask for. */
#define BOMB BIT(ITEM_BOMB_GLOVE)
#define TAUNT BIT(ITEM_TAUNTER)
#define CODEBOT SPECIAL_BIT(SPECIAL_CODEBOT)

/* A gold bolt kept out of relaxed's and standard's progression (LOCF_NO_PROGRESSION). */
#define NOPROG LOCF_NO_PROGRESSION

/* A planet as a row's `planets`. */
#define ON(level) (1u << (level))

/* A row's vanilla reward, as a rando_reward initialiser. */
#define ITEM(i) {REWARD_ITEM, (i)}
#define PLANET(p) {REWARD_PLANET, (p)}
#define GOLD {REWARD_GOLD_BOLT, 0}
#define NONE {REWARD_NONE, 0}

/* A row of each kind of location, as a rando_location initialiser: an NPC or pickup's item (the
 * weapons and the gadgets are two pools), a vendor slot, an infobot, a gold bolt, a fixed one. The
 * _X forms take `any` (at least one of these items) and `planets` too. */
#define GIVE_X(name, level, item, pool, step, flags, hard, soft, any, planets)                     \
    {name, LOC_GIVE, level, item, pool, ITEM(item), step, flags, hard, soft, any, planets}
#define GIVE_W(name, level, item, step, flags, hard, soft)                                         \
    GIVE_X(name, level, item, POOL_WEAPONS, step, flags, hard, soft, 0, 0)
#define GIVE_G(name, level, item, step, flags, hard, soft)                                         \
    GIVE_X(name, level, item, POOL_GADGETS, step, flags, hard, soft, 0, 0)
#define VENDOR(name, level, item, step, flags)                                                     \
    {name, LOC_VENDOR, level, item, POOL_VENDOR, ITEM(item), step, flags, 0, 0, 0, 0}
#define INFOBOT(name, level, mission, planet, step, hard, soft)                                    \
    {name, LOC_INFOBOT, level, mission, POOL_PLANETS, PLANET(planet), step, 0, hard, soft, 0, 0}
#define GOLDBOLT(name, level, slot, step, flags, hard, soft, any)                                  \
    {name, LOC_GOLD, level, slot, POOL_GOLD, GOLD, step, flags, hard, soft, any, 0}
#define FIXED_X(name, level, reward, step, flags, hard, soft, any, planets)                        \
    {name, LOC_FIXED, level, 0, 0, reward, step, flags, hard, soft, any, planets}
#define FIXED(name, level, reward, step, flags, hard, soft)                                        \
    {name, LOC_FIXED, level, 0, 0, reward, step, flags, hard, soft, 0, 0}

/* ---- the locations ---- */

/* Every location of the game, by level in the order the game reaches them. Each row's columns are
 * the rando_location's (rando.h); the macros above fill the usual ones. The comment above each
 * level quotes what the game says it takes. */
const rando_location rando_locations[] = {
    // Veldin: the game's start. The Bomb Glove: init_level_item_inventory gives it at a level start
    // while none is owned. The ship's way to Novalis is open from the start.
    {"Veldin: the starting Bomb Glove",
     LOC_START,
     LEVEL_VELDIN,
     ITEM_BOMB_GLOVE,
     POOL_WEAPONS,
     ITEM(ITEM_BOMB_GLOVE),
     0,
     0,
     0,
     0,
     0,
     0},
    FIXED("Veldin: the way to Novalis", LEVEL_VELDIN, PLANET(LEVEL_NOVALIS), 1, 0, 0, 0),

    // Novalis: "Buy Infobot from mechanic" (the_plumber_update), "Find a new ship"
    // (update_agnogg_ship). Both take only walking.
    VENDOR("Novalis: the vendor's Pyrocitor", LEVEL_NOVALIS, ITEM_PYROCITOR, 2, 0),
    FIXED("Novalis: the coordinates of Aridia", LEVEL_NOVALIS, PLANET(LEVEL_ARIDIA), 2, 0, 0, 0),
    FIXED(
        "Novalis: Agnogg's ship, the coordinates of Kerwan",
        LEVEL_NOVALIS,
        PLANET(LEVEL_KERWAN),
        3,
        0,
        0,
        0
    ),
    GOLDBOLT("Novalis: gold bolt 1", LEVEL_NOVALIS, 0, 3, 0, 0, 0, 0),
    GOLDBOLT("Novalis: gold bolt 2", LEVEL_NOVALIS, 1, 3, 0, HYDROPACK, 0, 0),
    GOLDBOLT("Novalis: gold bolt 3", LEVEL_NOVALIS, 2, 3, 0, 0, 0, BOMB | DEVAST | VISI),

    // Aridia: "Eliminate sandsharks for Hoverboard" (Skid McMarx); "You will need a Gadgetron
    // Swingshot to traverse this area" on the way to the Trespasser's pickup; "If you want to
    // impress this Agent, you'll have to win a Hoverboard race ... in Blackwater City on Planet
    // Rilgar", "Talk to agent after winning race" (the Sonic Summoner).
    GIVE_X("Aridia: Skid McMarx", LEVEL_ARIDIA, ITEM_HOVERBOARD, POOL_ITEMS, 5, 0, 0, 0, 0, 0),
    GIVE_G("Aridia: the Trespasser's pickup", LEVEL_ARIDIA, ITEM_TRESPASSER, 6, 0, SWING, 0),
    GIVE_X(
        "Aridia: Skid's agent, after the race",
        LEVEL_ARIDIA,
        ITEM_SONIC_SUMMONER,
        POOL_GADGETS,
        21,
        0,
        SPECIAL_BIT(SPECIAL_ZOOMERATOR),
        0,
        0,
        ON(LEVEL_RILGAR)
    ),
    GOLDBOLT("Aridia: gold bolt 1", LEVEL_ARIDIA, 0, 7, 0, 0, 0, BOMB | DEVAST | VISI),
    GOLDBOLT("Aridia: gold bolt 2", LEVEL_ARIDIA, 1, 7, 0, 0, 0, 0),
    GOLDBOLT("Aridia: gold bolt 3", LEVEL_ARIDIA, 2, 7, 0, MAGNE, 0, 0),
    GOLDBOLT("Aridia: gold bolt 4", LEVEL_ARIDIA, 3, 7, 0, SWING, 0, 0),

    // Kerwan: "Buy Heli-Pack from Al" at the landing; "You'll need your new Heli-Pack's Stretch
    // Jump feature to cross this gap" to the fitness course and "Buy Swingshot from trainer";
    // "You'll need your Swingshot to get to the next barge" to the infobot. The Thruster-Pack has
    // the same jumps in the help text, but the hero's code tests the Heli-Pack's owned byte for all
    // of them (hero_high_jump_input, update_hero_idle_and_item_input), so only that opens the gap.
    GIVE_G("Kerwan: Big Al", LEVEL_KERWAN, ITEM_HELI_PACK, 8, 0, 0, 0),
    VENDOR("Kerwan: the vendor's Blaster", LEVEL_KERWAN, ITEM_BLASTER, 8, 0),
    // Helga: the fitness course is play-tested without the Heli-Pack, despite the hint above.
    GIVE_G("Kerwan: Helga", LEVEL_KERWAN, ITEM_SWINGSHOT, 9, 0, 0, 0),
    INFOBOT("Kerwan: the infobot", LEVEL_KERWAN, 3, LEVEL_EUDORA, 10, WALK, 0),
    GOLDBOLT("Kerwan: gold bolt 1", LEVEL_KERWAN, 0, 11, 0, 0, 0, 0),
    GOLDBOLT("Kerwan: gold bolt 2", LEVEL_KERWAN, 1, 11, 0, HELI, 0, 0),
    GOLDBOLT("Kerwan: gold bolt 3", LEVEL_KERWAN, 2, 11, 0, HELI, 0, 0),

    // Eudora: "You'll need a Gadgetron Trespasser to get past this security door". Play-tested:
    // the Suck Cannon pickup needs only the Heli-Pack (hard); the door's Trespasser stays soft. Blarg's
    // coordinates are behind the door (issue #25).
    VENDOR("Eudora: the vendor's Glove of Doom", LEVEL_EUDORA, ITEM_GLOVE_OF_DOOM, 12, LOCF_PRICEY),
    GIVE_W("Eudora: Suck Cannon Pickup", LEVEL_EUDORA, ITEM_SUCK_CANNON, 12, 0, HELI, TRESP),
    FIXED(
        "Eudora: the coordinates of Blarg",
        LEVEL_EUDORA,
        PLANET(LEVEL_BLARG),
        13,
        0,
        WALK | TRESP,
        0
    ),
    GOLDBOLT("Eudora: gold bolt", LEVEL_EUDORA, 0, 13, 0, HELI, 0, 0),

    // Blarg: Clank "explore outside the station" without the O2 Mask, Ratchet with it: both lead
    // to the Hydrodisplacer's pickup, so it needs neither, but played without the Trespasser it
    // cannot be had (issue #25); Fred and the infobot can. "Buy Grindboots" from Fred.
    VENDOR("Blarg: the vendor's Taunter", LEVEL_BLARG, ITEM_TAUNTER, 14, 0),
    GIVE_G(
        "Blarg: the Hydrodisplacer's pickup",
        LEVEL_BLARG,
        ITEM_HYDRODISPLACER,
        14,
        0,
        TRESP,
        0
    ),
    GIVE_G("Blarg: Fred", LEVEL_BLARG, ITEM_GRINDBOOTS, 15, 0, WALK, 0),
    FIXED(
        "Blarg: the shuttle, the coordinates of Rilgar",
        LEVEL_BLARG,
        PLANET(LEVEL_RILGAR),
        16,
        0,
        0,
        0
    ),
    GOLDBOLT("Blarg: gold bolt 1", LEVEL_BLARG, 0, 17, 0, O2, 0, 0),
    GOLDBOLT("Blarg: gold bolt 2", LEVEL_BLARG, 1, 17, 0, HELI, 0, 0),

    // Rilgar: "You need a Hoverboard to race", "Bribe Bouncer with 4,000 bolts"; "Purchase the
    // R.Y.N.O." for 150,000 bolts. Relaxed also asks the bouncer's route for the Hydrodisplacer
    // (rando_requirement, solver.c).
    VENDOR("Rilgar: the vendor's Mine Glove", LEVEL_RILGAR, ITEM_MINE_GLOVE, 18, LOCF_PRICEY),
    GIVE_W("Rilgar: the shady salesman", LEVEL_RILGAR, ITEM_RYNO, 18, LOCF_COSTLY, HELI, 0),
    FIXED(
        "Rilgar: the bouncer, the coordinates of Umbris",
        LEVEL_RILGAR,
        PLANET(LEVEL_UMBRIS),
        19,
        0,
        WALK,
        0
    ),
    GOLDBOLT("Rilgar: gold bolt 1", LEVEL_RILGAR, 0, 20, 0, HELI, 0, 0),
    GOLDBOLT("Rilgar: gold bolt 2", LEVEL_RILGAR, 1, 20, NOPROG, HELI | SWING | HYDRO | O2, 0, 0),

    // Umbris: "To progress any further in this area, you must have a Gadgetron Hydrodisplacer".
    FIXED(
        "Umbris: the coordinates of Batalia",
        LEVEL_UMBRIS,
        PLANET(LEVEL_BATALIA),
        22,
        0,
        HYDRO | WALK,
        0
    ),
    GOLDBOLT("Umbris: gold bolt 1", LEVEL_UMBRIS, 0, 23, 0, HELI | SWING | HYDRO, 0, 0),
    GOLDBOLT("Umbris: gold bolt 2", LEVEL_UMBRIS, 1, 23, 0, HELI | SWING, 0, 0),

    // Batalia: "There is nothing you can do here without a pair of Grindboots". Play-tested: the
    // turret needs Magneboots, Orxon nothing, the deserter Grindboots (hard); the hint stays soft.
    VENDOR("Batalia: the vendor's Devastator", LEVEL_BATALIA, ITEM_DEVASTATOR, 24, LOCF_COSTLY),
    GIVE_G(
        "Batalia: the turret's commando", LEVEL_BATALIA, ITEM_METAL_DETECTOR, 24, 0, MAGNE, GRIND
    ),
    FIXED(
        "Batalia: the commando, the coordinates of Orxon",
        LEVEL_BATALIA,
        PLANET(LEVEL_ORXON),
        25,
        0,
        0,
        GRIND
    ),
    FIXED(
        "Batalia: the deserter, the coordinates of Gaspar",
        LEVEL_BATALIA,
        PLANET(LEVEL_GASPAR),
        25,
        0,
        GRIND,
        0
    ),
    GOLDBOLT("Batalia: gold bolt 1", LEVEL_BATALIA, 0, 26, 0, HELI, 0, 0),
    GOLDBOLT("Batalia: gold bolt 2", LEVEL_BATALIA, 1, 26, 0, 0, 0, 0),

    // Gaspar: "Find the Pilot's Helmet".
    VENDOR("Gaspar: the vendor's Walloper", LEVEL_GASPAR, ITEM_WALLOPER, 27, LOCF_PRICEY),
    // As Panda291's RAC1 world has it: no Heli-Pack.
    GIVE_G("Gaspar: the Pilot's Helmet's pickup", LEVEL_GASPAR, ITEM_PILOTS_HELMET, 27, 0, 0, 0),
    GOLDBOLT("Gaspar: gold bolt 1", LEVEL_GASPAR, 0, 28, 0, HELI, 0, 0),
    GOLDBOLT("Gaspar: gold bolt 2", LEVEL_GASPAR, 1, 28, 0, HELI | SWING, 0, 0),

    // Orxon: "Clank will have to take care of this one": landing without the O2 Mask starts Clank
    // (update_hero_relocation_trigger), and he finds the Magneboots ("your feet appear to be too
    // small to equip them") and "Catch the Infobot". The mod shows the game no O2 Mask until that is
    // done, so these need nothing. "Explore as Ratchet" takes the mask.
    VENDOR("Orxon: the vendor's Visibomb Gun", LEVEL_ORXON, ITEM_VISIBOMB, 29, LOCF_COSTLY),
    GIVE_G("Orxon: Clank finds the Magneboots", LEVEL_ORXON, ITEM_MAGNEBOOTS, 29, 0, 0, 0),
    INFOBOT("Orxon: Clank's infobot", LEVEL_ORXON, 2, LEVEL_POKITARU, 29, 0, 0),
    INFOBOT("Orxon: Ratchet's infobot", LEVEL_ORXON, 4, LEVEL_HOVEN, 36, O2 | MAGNE | WALK, 0),
    GOLDBOLT(
        "Orxon: gold bolt 1",
        LEVEL_ORXON, 0, 36, NOPROG,
        HELI | SWING | MAGNE | VISI | O2,
        0, 0
    ),
    GOLDBOLT("Orxon: gold bolt 2", LEVEL_ORXON, 1, 36, 0, HELI | SWING | MAGNE | O2, 0, 0),

    // Pokitaru: "Buy Thrusterpack from Bob", "If you're going to open the jet fighter garage, you
    // should stop by Bob's Roboshack" (the Power Slam switch), "You need the Pilot's Helmet to fly
    // this plane", "Destroy Blarg ships for O2 Mask": the mask takes all of them. The Persuader
    // trade consumes the player's real Raritanium even when its reward is shuffled.
    VENDOR("Pokitaru: the vendor's Decoy Glove", LEVEL_POKITARU, ITEM_DECOY_GLOVE, 30, LOCF_PRICEY),
    // Bob, and the Persuader below, as Panda291's RAC1 world has them: no Heli-Pack.
    GIVE_G("Pokitaru: Bob", LEVEL_POKITARU, ITEM_THRUSTER_PACK, 30, 0, 0, 0),
    GIVE_G(
        "Pokitaru: the resort owner", LEVEL_POKITARU, ITEM_O2_MASK, 31, 0, THRUST | HELMET | HELI, 0
    ),
    {"Pokitaru: the Persuader", LOC_SPECIAL, LEVEL_POKITARU, 5, POOL_ITEMS,
     ITEM(ITEM_PERSUADER), 36, 0, SPECIAL_BIT(SPECIAL_RARITANIUM) | TRESP | HYDRO, 0, 0, 0},
    GOLDBOLT("Pokitaru: gold bolt", LEVEL_POKITARU, 0, 33, 0, THRUST | SWING, 0, 0),

    // Hoven: "With this Hydro-Pack, Ratchet can travel more quickly underwater. Get it, you'll need
    // it." "You need a Devastator to take out that helicopter!" (play expects it; the game's hint,
    // not a wall).
    VENDOR("Hoven: the vendor's Drone Device", LEVEL_HOVEN, ITEM_DRONE_DEVICE, 37, LOCF_PRICEY),
    // The flooded route to Edwina requires the Hydrodisplacer at every difficulty; as Panda291's
    // RAC1 world has it, no Heli-Pack.
    GIVE_G("Hoven: Edwina", LEVEL_HOVEN, ITEM_HYDRO_PACK, 37, 0, HYDRO, 0),
    FIXED(
        "Hoven: the coordinates of Gemlik",
        LEVEL_HOVEN,
        PLANET(LEVEL_GEMLIK),
        38,
        0,
        HELI,
        DEVAST | HYDROPACK
    ),
    GOLDBOLT("Hoven: gold bolt 1", LEVEL_HOVEN, 0, 39, 0, 0, 0, 0),
    // The water cave's bolt, as Panda291's RAC1 world has it: the Hydrodisplacer alone.
    GOLDBOLT("Hoven: gold bolt 2", LEVEL_HOVEN, 1, 39, 0, HYDRO, 0, 0),

    // Gemlik Base: its walls are walked with the Magneboots. "Those pulsing towers control the
    // force fields. In order to knock them all out, you're going to need the Gadgetron Devastator
    // or the Visibomb Gun." The Qwark fight as Panda291's RAC1 world has it: the Trespasser, and
    // no Pilot's Helmet.
    FIXED_X(
        "Gemlik: the coordinates of Oltanis",
        LEVEL_GEMLIK,
        PLANET(LEVEL_OLTANIS),
        40,
        0,
        MAGNE | TRESP | WALK,
        0,
        DEVAST | VISI,
        0
    ),
    GOLDBOLT(
        "Gemlik: gold bolt",
        LEVEL_GEMLIK, 0, 40, NOPROG,
        HELI | SWING | MAGNE | VISI | O2,
        0, 0
    ),

    // Oltanis: "Purchase Gadgetron PDA from 'Steve'", the Morph-o-Ray's pickup, "Buy Infobot from
    // scrap merchant" (Sam).
    VENDOR("Oltanis: the vendor's Tesla Claw", LEVEL_OLTANIS, ITEM_TESLA_CLAW, 41, LOCF_COSTLY),
    GIVE_G("Oltanis: the PDA's seller", LEVEL_OLTANIS, ITEM_PDA, 41, 0, MAGNE, 0),
    GIVE_W(
        "Oltanis: the Morph-o-Ray's pickup", LEVEL_OLTANIS, ITEM_MORPH_O_RAY, 42, 0, SWING, 0
    ),
    FIXED(
        "Oltanis: Sam, the coordinates of Quartu",
        LEVEL_OLTANIS,
        PLANET(LEVEL_QUARTU),
        43,
        0,
        GRIND | SWING,
        0
    ),
    GOLDBOLT("Oltanis: gold bolt 1", LEVEL_OLTANIS, 0, 44, NOPROG, SWING | MAGNE | GRIND, 0, 0),
    GOLDBOLT("Oltanis: gold bolt 2", LEVEL_OLTANIS, 1, 44, 0, SWING, 0, 0),
    GOLDBOLT("Oltanis: gold bolt 3", LEVEL_OLTANIS, 2, 44, 0, MAGNE, 0, 0),
    GOLDBOLT("Oltanis: gold bolt 4", LEVEL_OLTANIS, 3, 44, 0, MAGNE, 0, 0),

    // Quartu: the swimming route to the Bolt Grabber needs Hydro-Pack; the
    // scientist needs Swingshot. The disguise route needs Hologuise and Thruster-Pack.
    GIVE_X(
        "Quartu: the Bolt Grabber's pickup", LEVEL_QUARTU, ITEM_BOLT_GRABBER, POOL_ITEMS, 45, 0, HYDROPACK | O2, 0, 0, 0
    ),
    FIXED(
        "Quartu: the scientist, the coordinates of Kalebo III",
        LEVEL_QUARTU,
        PLANET(LEVEL_KALEBO),
        46,
        0,
        SWING,
        0
    ),
    FIXED(
        "Quartu: in disguise, the coordinates of Drek's Fleet",
        LEVEL_QUARTU,
        PLANET(LEVEL_FLEET),
        50,
        0,
        HOLO | THRUST | WALK,
        HYDROPACK
    ),
    GOLDBOLT("Quartu: gold bolt 1", LEVEL_QUARTU, 0, 49, 0, HELI | THRUST | SWING | HOLO, 0, 0),
    GOLDBOLT("Quartu: gold bolt 2", LEVEL_QUARTU, 1, 49, 0, SWING | CODEBOT, 0, 0),

    // Kalebo III: "Win the Hoverboard race ... Race for Hologuise" ("If you want to enter this
    // race, you need a hoverboard"), "Ride the Grind Rail" to the help desk.
    GIVE_G(
        "Kalebo III: the Gadgetron CEO's race",
        LEVEL_KALEBO,
        ITEM_HOLOGUISE,
        47,
        0,
        HOVER | GRIND | WALK,
        0
    ),
    GIVE_X("Kalebo III: the help desk", LEVEL_KALEBO, ITEM_MAP_O_MATIC, POOL_ITEMS, 48, 0, GRIND | SWING, 0, 0, 0),
    GOLDBOLT("Kalebo III: gold bolt 1", LEVEL_KALEBO, 0, 49, 0, GRIND, 0, 0),
    GOLDBOLT("Kalebo III: gold bolt 2", LEVEL_KALEBO, 1, 49, 0, GRIND, 0, 0),

    // Drek's Fleet: the CodeBot's water route needs Hydro-Pack and O2 Mask.
    // Fleet access always needs Hologuise, including Expert logic. The infobot as Panda291's RAC1
    // world has it: the Pilot's Helmet, and no O2 Mask.
    INFOBOT(
        "Drek's Fleet: the infobot",
        LEVEL_FLEET,
        3,
        LEVEL_VELDIN2,
        51,
        MAGNE | HELMET | SWING | HOLO,
        0
    ),
    GOLDBOLT("Drek's Fleet: gold bolt 1", LEVEL_FLEET, 0, 52, 0, HYDROPACK | O2, 0, 0),
    GOLDBOLT(
        // The side path with the robot guards, as Panda291's RAC1 world has it.
        "Drek's Fleet: gold bolt 2",
        LEVEL_FLEET, 1, 52, 0,
        HELMET | SWING | MAGNE | HOLO,
        0, 0
    ),

    // Veldin, again: "Save Ratchet's planet".
    GOLDBOLT(
        "Veldin (return): gold bolt 1",
        LEVEL_VELDIN2, 0, 53, 0,
        TAUNT | HELI | THRUST | SWING | HYDRO | TRESP | MAGNE,
        0, 0
    ),
    GOLDBOLT(
        "Veldin (return): gold bolt 2",
        LEVEL_VELDIN2, 1, 53, 0,
        HELI | THRUST | SWING | HYDRO | TRESP | MAGNE,
        0, 0
    ),
    GOLDBOLT(
        "Veldin (return): gold bolt 3",
        LEVEL_VELDIN2, 2, 53, 0,
        HELI | THRUST | SWING | HYDRO | TRESP | MAGNE | GRIND,
        0, 0
    ),
    FIXED(
        // As Panda291's RAC1 world has it: no Heli-Pack.
        "Veldin (return): Drek", LEVEL_VELDIN2, NONE, 54, LOCF_GOAL, MAGNE | TRESP | HYDRO | THRUST | SWING, O2
    ),
#ifdef ITEM_RANDOMIZER_EXTENDED_POOLS
    {"Gold weapon case: Bomb Glove",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     10,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 10},
     55,
     LOCF_COSTLY,
     0,
     0,
     0,
     0},
    {"Gold weapon case: Pyrocitor",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     16,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 16},
     55,
     LOCF_COSTLY,
     0,
     0,
     0,
     0},
    {"Gold weapon case: Blaster",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     15,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 15},
     55,
     LOCF_COSTLY,
     0,
     0,
     0,
     0},
    {"Gold weapon case: Glove of Doom",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     20,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 20},
     55,
     LOCF_COSTLY,
     0,
     0,
     0,
     0},
    {"Gold weapon case: Mine Glove",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     17,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 17},
     55,
     LOCF_COSTLY,
     0,
     0,
     0,
     0},
    {"Gold weapon case: Devastator",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     11,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 11},
     55,
     LOCF_COSTLY,
     0,
     0,
     0,
     0},
    {"Gold weapon case: Decoy Glove",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     ITEM_DECOY_GLOVE,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, ITEM_DECOY_GLOVE},
     55,
     LOCF_COSTLY,
     0,
     0,
     0,
     0},
    {"Gold weapon case: Tesla Claw",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     ITEM_TESLA_CLAW,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, ITEM_TESLA_CLAW},
     55,
     LOCF_COSTLY,
     0,
     0,
     0,
     0},
    {"Gold weapon case: Suck Cannon",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     9,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 9},
     55,
     LOCF_COSTLY,
     0,
     0,
     0,
     0},
    {"Gold weapon case: Morph-o-Ray",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     ITEM_MORPH_O_RAY,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, ITEM_MORPH_O_RAY},
     55,
     LOCF_COSTLY,
     0,
     0,
     0,
     0},
#endif
    {"Rilgar: the Hoverboard race", LOC_SPECIAL, LEVEL_RILGAR, 0, POOL_ITEMS,
     {REWARD_SPECIAL, SPECIAL_ZOOMERATOR}, 16, 0, HOVER | HELI, 0, 0, 0},
    {"Hoven: the Foreman's Raritanium", LOC_SPECIAL, LEVEL_HOVEN, 1, POOL_ITEMS,
     {REWARD_SPECIAL, SPECIAL_RARITANIUM}, 38, 0, WALK, HYDROPACK, 0, 0},
    {"Drek's Fleet: the CodeBot", LOC_SPECIAL, LEVEL_FLEET, 2, POOL_ITEMS,
     {REWARD_SPECIAL, SPECIAL_CODEBOT}, 52, 0, HYDROPACK | O2, 0, 0, 0},
    {"Orxon: Premium Nanotech", LOC_SPECIAL, LEVEL_ORXON, 3, POOL_ITEMS,
     {REWARD_SPECIAL, SPECIAL_PREMIUM_NANOTECH}, 35, LOCF_PRICEY, O2 | WALK, 0, 0, 0},
    {"Orxon: Ultra Nanotech", LOC_SPECIAL, LEVEL_ORXON, 4, POOL_ITEMS,
     {REWARD_SPECIAL, SPECIAL_ULTRA_NANOTECH}, 36, LOCF_COSTLY, O2 | WALK, 0, 0, 0},

};

/* How many rows the table has. */
const size_t rando_location_count = sizeof rando_locations / sizeof rando_locations[0];

/* ---- what the game says of an item ---- */

/* The tutorials the game asks for right after it gives an item, the same ids on both discs. Each
 * belongs to the item; given something else in its place, the message would teach what is not
 * there. */
const rando_item_help rando_item_helps[] = {
    {ITEM_HOVERBOARD, 0x7D0},
    {ITEM_TRESPASSER, 0x7D9},
    {ITEM_GRINDBOOTS, 0x1775},
    {ITEM_PILOTS_HELMET, 0x2328},
    {ITEM_O2_MASK, 0x2AF8},
    {ITEM_THRUSTER_PACK, 0x2AFB},
    {ITEM_MORPH_O_RAY, 0x36B0},
    {ITEM_MAP_O_MATIC, 0x3E82},
};
const size_t rando_item_help_count = sizeof rando_item_helps / sizeof rando_item_helps[0];

/* The game's words for a reward: every level has these, unlike the ones a level gives its own items
 * in, and each is in the player's language (help_msgs). */
static const uint16_t k_item_names[RANDO_ITEM_COUNT] = {
    [ITEM_HELI_PACK] = 0x4E6E,
    [ITEM_THRUSTER_PACK] = 0x4E6D,
    [ITEM_HYDRO_PACK] = 0x4E6F,
    [ITEM_SONIC_SUMMONER] = 0x4E6A,
    [ITEM_O2_MASK] = 0x4E6B,
    [ITEM_PILOTS_HELMET] = 0x4E6C,
    [ITEM_WRENCH] = 0x4E46,
    [ITEM_SUCK_CANNON] = 0x4E4A,
    [ITEM_BOMB_GLOVE] = 0x4E48,
    [ITEM_DEVASTATOR] = 0x4E4D,
    [ITEM_SWINGSHOT] = 0x4E61,
    [ITEM_VISIBOMB] = 0x4E4F,
    [ITEM_TAUNTER] = 0x4E51,
    [ITEM_BLASTER] = 0x4E47,
    [ITEM_PYROCITOR] = 0x4E49,
    [ITEM_MINE_GLOVE] = 0x4E43,
    [ITEM_WALLOPER] = 0x4E45,
    [ITEM_TESLA_CLAW] = 0x4E4B,
    [ITEM_GLOVE_OF_DOOM] = 0x4E4C,
    [ITEM_MORPH_O_RAY] = 0x4E44,
    [ITEM_HYDRODISPLACER] = 0x4E62,
    [ITEM_RYNO] = 0x4E4E,
    [ITEM_DRONE_DEVICE] = 0x4E42,
    [ITEM_DECOY_GLOVE] = 0x4E52,
    [ITEM_TRESPASSER] = 0x4E63,
    [ITEM_METAL_DETECTOR] = 0x4E65,
    [ITEM_MAGNEBOOTS] = 0x4E67,
    [ITEM_GRINDBOOTS] = 0x4E68,
    [ITEM_HOVERBOARD] = 0x4E69,
    [ITEM_HOLOGUISE] = 0x4E64,
    [ITEM_PDA] = 0x4E66,
    [ITEM_MAP_O_MATIC] = 0x4E70,
    [ITEM_BOLT_GRABBER] = 0x4E78,
    [ITEM_PERSUADER] = 0x4E73,
};
static const uint16_t k_planet_names[LEVEL_COUNT] = {
    0x4EDE, 0x4ECD, 0x4ECE, 0x4ECF, 0x4ED0, 0x4ED1, 0x4ED2, 0x4ED3, 0x4ED4, 0x4ED5,
    0x4ED6, 0x4ED7, 0x4ED8, 0x4EC6, 0x4EDA, 0x4EDB, 0x4EDC, 0x4ECA, 0x4EDE,
};

/* The message id of a reward's name; 0 for none. */
int rando_reward_text(rando_reward r) {
    // An item, a planet or a gold bolt each has its own table of names.
    if (r.kind == REWARD_GOLD_WEAPON) {
        return r.value < RANDO_ITEM_COUNT ? k_item_names[r.value] : 0;
    }
    switch (r.kind) {
        case REWARD_ITEM:
            return r.value < RANDO_ITEM_COUNT ? k_item_names[r.value] : 0;
        case REWARD_PLANET:
            return r.value < LEVEL_COUNT ? k_planet_names[r.value] : 0;
        case REWARD_GOLD_BOLT:
            return RANDO_TEXT_GOLD_BOLT;
        default:
            return 0;
    }
}

/* The NPC and its spawned infobot are one check, with one persistent reward. */
int rando_infobot_mission(const rando_location* l) {
    if (l->kind == LOC_INFOBOT) return l->key;
    if (l->kind != LOC_FIXED || l->vanilla.kind != REWARD_PLANET) return -1;
    if (l->level == LEVEL_BLARG && l->vanilla.value == LEVEL_RILGAR) return 0;
    if (l->level == LEVEL_UMBRIS && l->vanilla.value == LEVEL_BATALIA) return 3;
    return -1;
}
