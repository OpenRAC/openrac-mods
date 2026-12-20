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
 *   - `hard`, `any`, `any2` and `planets`, what a location cannot be had without: Panda291's RAC1
 *     world's rules (https://github.com/Panda291/Archipelago/tree/main/worlds/rac1, its
 *     logic.py), the same for every difficulty. A row needs all of `hard`, one of `any` (when it
 *     has any) and one of `any2`; the groups are its JUMP (a pack that jumps), EXPLOSIVE,
 *     LONG/MEDIUM/SHORT_RANGE weapons. `soft` is no longer used (0).
 *
 * What the mission list says a place costs is not counted. A slot or an NPC that sells for more
 * than a player has early is LOCF_COSTLY or LOCF_PRICEY: the difficulty decides only whether such
 * a purchase may hold progression. (The Archipelago world asks for the bolts instead: its
 * vendor_logic, after Panda291's.)
 *
 * Each gold bolt and skill point asks for what Panda291's world asks. With the gold_bolt_progression
 * setting (G: codes) a gold bolt may hold what the way on needs; without it no gold bolt does, and
 * its reward is still had, late or early.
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

/* Weapons some rule asks for. */
#define BOMB BIT(ITEM_BOMB_GLOVE)
#define TAUNT BIT(ITEM_TAUNTER)
#define RYNO BIT(ITEM_RYNO)
#define MINE BIT(ITEM_MINE_GLOVE)
#define BLASTER BIT(ITEM_BLASTER)
#define PYRO BIT(ITEM_PYROCITOR)
#define SUCK BIT(ITEM_SUCK_CANNON)
#define TESLA BIT(ITEM_TESLA_CLAW)
#define CODEBOT SPECIAL_BIT(SPECIAL_CODEBOT)

/* What only a skill point asks for. */
#define MORPH BIT(ITEM_MORPH_O_RAY)
#define ZOOM SPECIAL_BIT(SPECIAL_ZOOMERATOR)

/* The rules' groups, as Panda291's RAC1 Archipelago world names them (worlds/rac1/logic.py). */
#define JUMP (HELI | THRUST) /* an improved jump */
#define EXPLOSIVE (VISI | RYNO | BOMB | MINE | DEVAST)
#define LONG_RANGE (VISI | DEVAST)
#define MEDIUM_RANGE (VISI | RYNO | DEVAST | BLASTER)
#define SHORT_RANGE (VISI | RYNO | PYRO | BLASTER | SUCK | DEVAST | TESLA)

/* The items some rule asks for, which the solver places first: the union of the ones above. */
const uint64_t rando_progression_items = HELI | THRUST | HYDROPACK | SONIC | O2 | HELMET | SWING
                                         | HYDRO | MAGNE | GRIND | HOVER | HOLO | TRESP | DEVAST
                                         | VISI | RYNO | BOMB | MINE | BLASTER | PYRO | SUCK | TESLA
                                         | TAUNT;

/* A planet as a row's `planets`. */
#define ON(level) (1u << (level))

/* A row's vanilla reward, as a rando_reward initialiser. */
#define ITEM(i) {REWARD_ITEM, (i)}
#define PLANET(p) {REWARD_PLANET, (p)}
#define GOLD {REWARD_GOLD_BOLT, 0}
#define NONE {REWARD_NONE, 0}
#define SPEC(i) {REWARD_SPECIAL, (i)}

/* A row of each kind of location, as a rando_location initialiser. Each takes `hard` (all of these
 * items), `any` and `any2` (at least one of each, when not 0). Nothing is `soft`: the logic has one
 * level. */
#define GIVE(name, level, item, pool, step, flags, hard, any, any2)                                \
    {name, LOC_GIVE, level, item, pool, ITEM(item), step, flags, hard, 0, any, 0, any2}
#define GIVE_W(name, level, item, step, flags, hard, any, any2)                                    \
    GIVE(name, level, item, POOL_WEAPONS, step, flags, hard, any, any2)
#define GIVE_G(name, level, item, step, flags, hard, any, any2)                                    \
    GIVE(name, level, item, POOL_GADGETS, step, flags, hard, any, any2)
#define GIVE_I(name, level, item, step, flags, hard, any, any2)                                    \
    GIVE(name, level, item, POOL_ITEMS, step, flags, hard, any, any2)
#define VENDOR(name, level, item, step, flags, hard)                                               \
    {name, LOC_VENDOR, level, item, POOL_VENDOR, ITEM(item), step, flags, hard, 0, 0, 0, 0}
#define INFOBOT(name, level, mission, planet, step, hard, any, any2)                               \
    {name, LOC_INFOBOT, level, mission, POOL_PLANETS, PLANET(planet), step, 0, hard, 0, any, 0, any2}
#define GOLDBOLT(name, level, slot, step, hard, any, any2)                                         \
    {name, LOC_GOLD, level, slot, POOL_GOLD, GOLD, step, 0, hard, 0, any, 0, any2}
#define FIXED(name, level, reward, step, flags, hard, any, any2)                                   \
    {name, LOC_FIXED, level, 0, 0, reward, step, flags, hard, 0, any, 0, any2}
#define SPECIAL(name, level, key, reward, step, flags, hard, any, any2)                            \
    {name, LOC_SPECIAL, level, key, POOL_ITEMS, reward, step, flags, hard, 0, any, 0, any2}
#define SKILL(name, level, flag, step, hard, any, any2)                                            \
    {name, LOC_SKILL, level, flag, 0, GOLD, step, 0, hard, 0, any, 0, any2}

/* ---- the locations ---- */

/* Every location of the game, by level in the order the game reaches them. Each rule is Panda291's
 * RAC1 world's (https://github.com/Panda291/Archipelago/tree/main/worlds/rac1, its logic.py and
 * data/locations.py), its name in the comment where it differs from ours. A gold bolt is matched to
 * theirs by what each asks for: theirs are named by place, ours numbered by the game's slot. */
const rando_location rando_locations[] = {
    // Veldin: the game's start. The Bomb Glove: init_level_item_inventory gives it at a level start
    // while none is owned. The ship's way to Novalis is open from the start.
    {"Veldin: the starting Bomb Glove", LOC_START, LEVEL_VELDIN, ITEM_BOMB_GLOVE, POOL_WEAPONS,
     ITEM(ITEM_BOMB_GLOVE), 0, 0, 0, 0, 0, 0, 0},
    FIXED("Veldin: the way to Novalis", LEVEL_VELDIN, PLANET(LEVEL_NOVALIS), 1, 0, 0, 0, 0),

    // Novalis.
    VENDOR("Novalis: the vendor's Pyrocitor", LEVEL_NOVALIS, ITEM_PYROCITOR, 2, 0, 0),
    FIXED("Novalis: the coordinates of Aridia", LEVEL_NOVALIS, PLANET(LEVEL_ARIDIA), 2, 0, 0, 0, 0),
    FIXED("Novalis: Agnogg's ship, the coordinates of Kerwan", LEVEL_NOVALIS, PLANET(LEVEL_KERWAN),
          3, 0, 0, 0, 0),
    GOLDBOLT("Novalis: gold bolt 1", LEVEL_NOVALIS, 0, 3, 0, 0, 0),         // Waterworks
    GOLDBOLT("Novalis: gold bolt 2", LEVEL_NOVALIS, 1, 3, HYDROPACK, 0, 0), // Amoeboid Caves
    GOLDBOLT("Novalis: gold bolt 3", LEVEL_NOVALIS, 2, 3, 0, EXPLOSIVE, 0), // Caves

    // Aridia.
    GIVE_I("Aridia: Skid McMarx", LEVEL_ARIDIA, ITEM_HOVERBOARD, 5, 0, 0, 0, 0),
    GIVE_G("Aridia: the Trespasser's pickup", LEVEL_ARIDIA, ITEM_TRESPASSER, 6, 0, SWING, 0, 0),
    GIVE_G("Aridia: Skid's agent, after the race", LEVEL_ARIDIA, ITEM_SONIC_SUMMONER, 21, 0,
           SPECIAL_BIT(SPECIAL_ZOOMERATOR), 0, 0),
    GOLDBOLT("Aridia: gold bolt 1", LEVEL_ARIDIA, 0, 7, 0, EXPLOSIVE, 0), // Sandshark Cave
    GOLDBOLT("Aridia: gold bolt 2", LEVEL_ARIDIA, 1, 7, 0, 0, 0),         // Island
    GOLDBOLT("Aridia: gold bolt 3", LEVEL_ARIDIA, 2, 7, MAGNE, 0, 0),     // Laser
    GOLDBOLT("Aridia: gold bolt 4", LEVEL_ARIDIA, 3, 7, SWING, 0, 0),     // Construction Zone

    // Kerwan.
    GIVE_G("Kerwan: Big Al", LEVEL_KERWAN, ITEM_HELI_PACK, 8, 0, 0, 0, 0),
    VENDOR("Kerwan: the vendor's Blaster", LEVEL_KERWAN, ITEM_BLASTER, 8, 0, 0),
    GIVE_G("Kerwan: Helga", LEVEL_KERWAN, ITEM_SWINGSHOT, 9, 0, 0, 0, 0),
    INFOBOT("Kerwan: the infobot", LEVEL_KERWAN, 3, LEVEL_EUDORA, 10, 0, JUMP, 0), // the robot train
    GOLDBOLT("Kerwan: gold bolt 1", LEVEL_KERWAN, 0, 11, 0, 0, 0), // Underpass
    // The slots as bordplate's Lawrence numbers them (mods/randomizer/Locations.lua).
    GOLDBOLT("Kerwan: gold bolt 2", LEVEL_KERWAN, 1, 11, HELI, 0, 0),           // Fitness Course Tower
    GOLDBOLT("Kerwan: gold bolt 3", LEVEL_KERWAN, 2, 11, 0, HELI | THRUST, 0), // Train Station

    // Eudora.
    VENDOR("Eudora: the vendor's Glove of Doom", LEVEL_EUDORA, ITEM_GLOVE_OF_DOOM, 12, 0, 0),
    GIVE_W("Eudora: Suck Cannon Pickup", LEVEL_EUDORA, ITEM_SUCK_CANNON, 12, 0, HELI, 0, 0),
    FIXED("Eudora: the coordinates of Blarg", LEVEL_EUDORA, PLANET(LEVEL_BLARG), 13, 0, SWING | TRESP,
          JUMP, 0), // the Robot Lieutenant
    GOLDBOLT("Eudora: gold bolt", LEVEL_EUDORA, 0, 13, HELI, 0, 0),

    // Blarg.
    VENDOR("Blarg: the vendor's Taunter", LEVEL_BLARG, ITEM_TAUNTER, 14, 0, 0),
    GIVE_G("Blarg: the Hydrodisplacer's pickup", LEVEL_BLARG, ITEM_HYDRODISPLACER, 14, 0, TRESP, 0, 0),
    GIVE_G("Blarg: Fred", LEVEL_BLARG, ITEM_GRINDBOOTS, 15, 0, SWING, 0, 0),
    FIXED("Blarg: the shuttle, the coordinates of Rilgar", LEVEL_BLARG, PLANET(LEVEL_RILGAR), 16, 0, 0,
          0, 0),
    GOLDBOLT("Blarg: gold bolt 1", LEVEL_BLARG, 0, 17, O2 | TRESP, 0, 0), // Outside
    GOLDBOLT("Blarg: gold bolt 2", LEVEL_BLARG, 1, 17, SWING, 0, 0),      // Cages

    // Rilgar.
    VENDOR("Rilgar: the vendor's Mine Glove", LEVEL_RILGAR, ITEM_MINE_GLOVE, 18, 0, 0),
    GIVE_W("Rilgar: the shady salesman", LEVEL_RILGAR, ITEM_RYNO, 18, LOCF_COSTLY, 0, JUMP, 0),
    FIXED("Rilgar: the bouncer, the coordinates of Umbris", LEVEL_RILGAR, PLANET(LEVEL_UMBRIS), 19, 0,
          SWING | HYDRO, JUMP, 0), // Locate Captain Qwark
    GOLDBOLT("Rilgar: gold bolt 1", LEVEL_RILGAR, 0, 20, 0, JUMP, 0),                  // Maze
    GOLDBOLT("Rilgar: gold bolt 2", LEVEL_RILGAR, 1, 20, SWING | HYDRO | O2, JUMP, 0), // Sewer Cave

    // Umbris.
    FIXED("Umbris: the coordinates of Batalia", LEVEL_UMBRIS, PLANET(LEVEL_BATALIA), 22, 0,
          HELI | SWING | HYDRO, 0, 0), // Defeat the Snagglebeast
    GOLDBOLT("Umbris: gold bolt 1", LEVEL_UMBRIS, 0, 23, HELI | SWING | HYDRO, 0, 0), // Jumping Down
    GOLDBOLT("Umbris: gold bolt 2", LEVEL_UMBRIS, 1, 23, HELI | SWING, 0, 0), // Lighthouse puzzle

    // Batalia.
    VENDOR("Batalia: the vendor's Devastator", LEVEL_BATALIA, ITEM_DEVASTATOR, 24, LOCF_COSTLY, 0),
    GIVE_G("Batalia: the turret's commando", LEVEL_BATALIA, ITEM_METAL_DETECTOR, 24, 0, MAGNE, 0, 0),
    FIXED("Batalia: the commando, the coordinates of Orxon", LEVEL_BATALIA, PLANET(LEVEL_ORXON), 25, 0,
          0, 0, 0),
    FIXED("Batalia: the deserter, the coordinates of Gaspar", LEVEL_BATALIA, PLANET(LEVEL_GASPAR), 25,
          0, GRIND, 0, 0), // Ride the Grindrail
    GOLDBOLT("Batalia: gold bolt 1", LEVEL_BATALIA, 0, 26, 0, JUMP, 0), // Cliffside
    GOLDBOLT("Batalia: gold bolt 2", LEVEL_BATALIA, 1, 26, 0, 0, 0),    // House Roof

    // Gaspar.
    VENDOR("Gaspar: the vendor's Walloper", LEVEL_GASPAR, ITEM_WALLOPER, 27, 0, 0),
    GIVE_G("Gaspar: the Pilot's Helmet's pickup", LEVEL_GASPAR, ITEM_PILOTS_HELMET, 27, 0, 0, 0, 0),
    GOLDBOLT("Gaspar: gold bolt 1", LEVEL_GASPAR, 0, 28, 0, JUMP, 0), // Volcano
    GOLDBOLT("Gaspar: gold bolt 2", LEVEL_GASPAR, 1, 28, SWING, 0, 0), // Destroy the Bombers

    // Orxon: landing without the O2 Mask starts Clank's part, which needs nothing; Ratchet's takes
    // the mask (the mod shows the game no O2 Mask until Clank's part is done).
    VENDOR("Orxon: the vendor's Visibomb Gun", LEVEL_ORXON, ITEM_VISIBOMB, 29, LOCF_COSTLY, O2),
    GIVE_G("Orxon: Clank finds the Magneboots", LEVEL_ORXON, ITEM_MAGNEBOOTS, 29, 0, 0, 0, 0),
    INFOBOT("Orxon: Clank's infobot", LEVEL_ORXON, 2, LEVEL_POKITARU, 29, 0, 0, 0),
    INFOBOT("Orxon: Ratchet's infobot", LEVEL_ORXON, 4, LEVEL_HOVEN, 36, O2 | HELI | MAGNE | SWING, 0,
            0), // Chase the Infobot
    GOLDBOLT("Orxon: gold bolt 1", LEVEL_ORXON, 0, 36, O2 | HELI | MAGNE | SWING | VISI, 0, 0), // Long Tunnel
    GOLDBOLT("Orxon: gold bolt 2", LEVEL_ORXON, 1, 36, O2, 0, 0), // Return to the Clank section

    // Pokitaru. The Persuader trade consumes the player's real Raritanium even when its reward is
    // shuffled.
    VENDOR("Pokitaru: the vendor's Decoy Glove", LEVEL_POKITARU, ITEM_DECOY_GLOVE, 30, 0, 0),
    GIVE_G("Pokitaru: Bob", LEVEL_POKITARU, ITEM_THRUSTER_PACK, 30, 0, 0, 0, 0),
    GIVE_G("Pokitaru: the resort owner", LEVEL_POKITARU, ITEM_O2_MASK, 31, 0, THRUST | HELMET, 0, 0),
    SPECIAL("Pokitaru: the Persuader", LEVEL_POKITARU, 5, ITEM(ITEM_PERSUADER), 36, 0,
            SPECIAL_BIT(SPECIAL_RARITANIUM) | TRESP | HYDRO, 0, 0),
    GOLDBOLT("Pokitaru: gold bolt", LEVEL_POKITARU, 0, 33, THRUST | SWING, 0, 0), // Waterfalls

    // Hoven.
    VENDOR("Hoven: the vendor's Drone Device", LEVEL_HOVEN, ITEM_DRONE_DEVICE, 37, 0, 0),
    GIVE_G("Hoven: Edwina", LEVEL_HOVEN, ITEM_HYDRO_PACK, 37, 0, HYDRO, 0, 0),
    FIXED("Hoven: the coordinates of Gemlik", LEVEL_HOVEN, PLANET(LEVEL_GEMLIK), 38, 0, 0, JUMP,
          SHORT_RANGE), // Destroy the Planetbuster
    GOLDBOLT("Hoven: gold bolt 1", LEVEL_HOVEN, 0, 39, 0, 0, 0),     // Moving wall jump
    GOLDBOLT("Hoven: gold bolt 2", LEVEL_HOVEN, 1, 39, HYDRO, 0, 0), // in the Water Cave

    // Gemlik Base.
    FIXED("Gemlik: the coordinates of Oltanis", LEVEL_GEMLIK, PLANET(LEVEL_OLTANIS), 40, 0,
          MAGNE | SWING | TRESP, JUMP, LONG_RANGE), // Defeat Captain Qwark
    GOLDBOLT("Gemlik: gold bolt", LEVEL_GEMLIK, 0, 40, VISI | TRESP, JUMP, 0), // Visibomb Hidden Tower

    // Oltanis.
    VENDOR("Oltanis: the vendor's Tesla Claw", LEVEL_OLTANIS, ITEM_TESLA_CLAW, 41, LOCF_COSTLY, 0),
    GIVE_G("Oltanis: the PDA's seller", LEVEL_OLTANIS, ITEM_PDA, 41, 0, MAGNE, 0, 0),
    GIVE_W("Oltanis: the Morph-o-Ray's pickup", LEVEL_OLTANIS, ITEM_MORPH_O_RAY, 42, 0, SWING, 0, 0),
    FIXED("Oltanis: Sam, the coordinates of Quartu", LEVEL_OLTANIS, PLANET(LEVEL_QUARTU), 43, 0, GRIND,
          0, 0), // Grindrail path: Scrap Merchant
    GOLDBOLT("Oltanis: gold bolt 1", LEVEL_OLTANIS, 0, 44, GRIND | MAGNE | SWING, 0, 0), // All Objectives
    GOLDBOLT("Oltanis: gold bolt 2", LEVEL_OLTANIS, 1, 44, GRIND | SWING, 0, 0), // Swingshot Upper Ledge
    GOLDBOLT("Oltanis: gold bolt 3", LEVEL_OLTANIS, 2, 44, MAGNE, 0, 0), // Magneboot path: near the bomber
    GOLDBOLT("Oltanis: gold bolt 4", LEVEL_OLTANIS, 3, 44, MAGNE, 0, 0), // Magneboot path: ledge hang

    // Quartu.
    GIVE_I("Quartu: the Bolt Grabber's pickup", LEVEL_QUARTU, ITEM_BOLT_GRABBER, 45, 0, O2 | HYDROPACK,
           0, 0), // Water Path
    FIXED("Quartu: the scientist, the coordinates of Kalebo III", LEVEL_QUARTU, PLANET(LEVEL_KALEBO), 46,
          0, SWING, 0, 0), // Giant Clank Fight
    FIXED("Quartu: in disguise, the coordinates of Drek's Fleet", LEVEL_QUARTU, PLANET(LEVEL_FLEET), 50,
          0, THRUST | HOLO | SWING, 0, 0), // Clank's mother
    GOLDBOLT("Quartu: gold bolt 1", LEVEL_QUARTU, 0, 49, THRUST | HOLO | SWING, 0, 0), // Behind Clank's mother
    GOLDBOLT("Quartu: gold bolt 2", LEVEL_QUARTU, 1, 49, SWING | CODEBOT, 0, 0),      // CodeBot door

    // Kalebo III.
    GIVE_G("Kalebo III: the Gadgetron CEO's race", LEVEL_KALEBO, ITEM_HOLOGUISE, 47, 0,
           HOVER | GRIND | SWING, MEDIUM_RANGE | BOMB, 0),
    GIVE_I("Kalebo III: the help desk", LEVEL_KALEBO, ITEM_MAP_O_MATIC, 48, 0, GRIND, 0, 0),
    GOLDBOLT("Kalebo III: gold bolt 1", LEVEL_KALEBO, 0, 49, GRIND, 0, 0), // Employee break room
    GOLDBOLT("Kalebo III: gold bolt 2", LEVEL_KALEBO, 1, 49, GRIND, 0, 0), // On the Grindrail

    // Drek's Fleet.
    INFOBOT("Drek's Fleet: the infobot", LEVEL_FLEET, 3, LEVEL_VELDIN2, 51,
            MAGNE | HELMET | HOLO | SWING, 0, 0), // Flagship
    GOLDBOLT("Drek's Fleet: gold bolt 1", LEVEL_FLEET, 0, 52, O2 | HYDROPACK, 0, 0), // Water section
    GOLDBOLT("Drek's Fleet: gold bolt 2", LEVEL_FLEET, 1, 52, MAGNE | HELMET | HOLO | SWING, 0, 0), // robot guards

    // Veldin, again.
    GOLDBOLT("Veldin (return): gold bolt 1", LEVEL_VELDIN2, 0, 53,
             MAGNE | THRUST | TRESP | HYDRO | TAUNT, 0, 0), // Taunter the horny toad
    GOLDBOLT("Veldin (return): gold bolt 2", LEVEL_VELDIN2, 1, 53, MAGNE | THRUST | TRESP | HYDRO, 0,
             0), // Platforms
    GOLDBOLT("Veldin (return): gold bolt 3", LEVEL_VELDIN2, 2, 53,
             MAGNE | THRUST | TRESP | HYDRO | GRIND | SWING, 0, 0), // Grindrail
    FIXED("Veldin (return): Drek", LEVEL_VELDIN2, NONE, 54, LOCF_GOAL,
          MAGNE | THRUST | TRESP | HYDRO | SWING, 0, 0),
#ifdef ITEM_RANDOMIZER_EXTENDED_POOLS
    {"Gold weapon case: Bomb Glove",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     10,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 10},
     55,
     LOCF_COSTLY,
     0, 0, 0, 0, 0},
    {"Gold weapon case: Pyrocitor",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     16,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 16},
     55,
     LOCF_COSTLY,
     0, 0, 0, 0, 0},
    {"Gold weapon case: Blaster",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     15,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 15},
     55,
     LOCF_COSTLY,
     0, 0, 0, 0, 0},
    {"Gold weapon case: Glove of Doom",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     20,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 20},
     55,
     LOCF_COSTLY,
     0, 0, 0, 0, 0},
    {"Gold weapon case: Mine Glove",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     17,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 17},
     55,
     LOCF_COSTLY,
     0, 0, 0, 0, 0},
    {"Gold weapon case: Devastator",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     11,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 11},
     55,
     LOCF_COSTLY,
     0, 0, 0, 0, 0},
    {"Gold weapon case: Decoy Glove",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     ITEM_DECOY_GLOVE,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, ITEM_DECOY_GLOVE},
     55,
     LOCF_COSTLY,
     0, 0, 0, 0, 0},
    {"Gold weapon case: Tesla Claw",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     ITEM_TESLA_CLAW,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, ITEM_TESLA_CLAW},
     55,
     LOCF_COSTLY,
     0, 0, 0, 0, 0},
    {"Gold weapon case: Suck Cannon",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     9,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, 9},
     55,
     LOCF_COSTLY,
     0, 0, 0, 0, 0},
    {"Gold weapon case: Morph-o-Ray",
     LOC_GOLD_CASE,
     LEVEL_NOVALIS,
     ITEM_MORPH_O_RAY,
     POOL_GOLD_WEAPONS,
     {REWARD_GOLD_WEAPON, ITEM_MORPH_O_RAY},
     55,
     LOCF_COSTLY,
     0, 0, 0, 0, 0},
#endif
    SPECIAL("Rilgar: the Hoverboard race", LEVEL_RILGAR, 0, SPEC(SPECIAL_ZOOMERATOR), 16, 0,
            HOVER, JUMP, 0),
    SPECIAL("Hoven: the Foreman's Raritanium", LEVEL_HOVEN, 1, SPEC(SPECIAL_RARITANIUM), 38,
            0, SWING, JUMP, 0), // Talk to the Miner
    SPECIAL("Drek's Fleet: the CodeBot", LEVEL_FLEET, 2, SPEC(SPECIAL_CODEBOT), 52, 0,
            O2 | HYDROPACK, 0, 0),
    SPECIAL("Orxon: Premium Nanotech", LEVEL_ORXON, 3, SPEC(SPECIAL_PREMIUM_NANOTECH), 35,
            LOCF_PRICEY, O2 | HELI, 0, 0),
    SPECIAL("Orxon: Ultra Nanotech", LEVEL_ORXON, 4, SPEC(SPECIAL_ULTRA_NANOTECH), 36,
            LOCF_COSTLY, O2 | HELI, 0, 0),

    // The skill points (RANDO_SKILL_POINT_COUNT), last so that a seed without them places as
    // before: locations only with "shuffle_skill_points", each a gold bolt to the pool. The key is
    // the game's flag; the rules Panda291's (its logic.py), as the Archipelago mod's ap_skills.h.
    // Oltanis's Shattered Glass ("the Visibomb Gun, or the Grindboots, Magneboots, Swingshot and a
    // medium-range weapon") asks for the second way alone: a rule may ask too much, not too little.
    SKILL("Novalis: skill point", LEVEL_NOVALIS, 0x00, 3, 0, LONG_RANGE, 0),             // Take Aim
    SKILL("Aridia: skill point 1", LEVEL_ARIDIA, 0x01, 21, SWING, 0, 0),                 // Swing it!
    SKILL("Aridia: skill point 2", LEVEL_ARIDIA, 0x02, 21, 0, MEDIUM_RANGE, 0),          // Transported
    SKILL("Kerwan: skill point 1", LEVEL_KERWAN, 0x03, 11, HELI, 0, 0),                  // Strike a pose
    SKILL("Kerwan: skill point 2", LEVEL_KERWAN, 0x04, 11, 0, LONG_RANGE, 0),            // Blimpy
    SKILL("Kerwan: skill point 3", LEVEL_KERWAN, 0x05, 11, 0, VISI | RYNO | DEVAST, 0),  // Qwarktastic
    SKILL("Eudora: skill point", LEVEL_EUDORA, 0x06, 13, 0, SHORT_RANGE, 0),             // Any Ten
    SKILL("Rilgar: skill point 1", LEVEL_RILGAR, 0x07, 20, HOVER | ZOOM, JUMP, 0),       // Tricky
    SKILL("Rilgar: skill point 2", LEVEL_RILGAR, 0x08, 20, MORPH, 0, 0),                 // Cluck, Cluck
    SKILL("Rilgar: skill point 3", LEVEL_RILGAR, 0x09, 20, HOVER, JUMP, 0),              // Speedy
    SKILL("Blarg: skill point", LEVEL_BLARG, 0x0A, 17, SWING, 0, 0),                     // Girl Trouble
    SKILL("Batalia: skill point 1", LEVEL_BATALIA, 0x0B, 26, GRIND, 0, 0),               // Jumper
    SKILL("Batalia: skill point 2", LEVEL_BATALIA, 0x0C, 26, MAGNE, 0, 0),               // Accuracy Counts
    SKILL("Batalia: skill point 3", LEVEL_BATALIA, 0x0D, 26, SONIC | MAGNE, 0, 0),       // Eat Lead
    SKILL("Gaspar: skill point 1", LEVEL_GASPAR, 0x0E, 28, 0, MEDIUM_RANGE, VISI | SWING), // Destroyed
    SKILL("Gaspar: skill point 2", LEVEL_GASPAR, 0x0F, 28, 0, 0, 0),                     // Gunner
    SKILL("Orxon: skill point 1", LEVEL_ORXON, 0x10, 36, O2 | HELI, VISI | DEVAST | BLASTER, 0), // Sniper
    SKILL("Orxon: skill point 2", LEVEL_ORXON, 0x11, 36, O2 | HELI | MAGNE | TAUNT, 0, 0), // Hey, Over Here!
    SKILL("Pokitaru: skill point 1", LEVEL_POKITARU, 0x12, 33, VISI, 0, 0),              // Alien Invasion
    SKILL("Pokitaru: skill point 2", LEVEL_POKITARU, 0x13, 33, 0, 0, 0),                 // Buried Treasure
    SKILL("Hoven: skill point 1", LEVEL_HOVEN, 0x14, 39, 0, 0, 0),                       // Pest Control
    SKILL("Hoven: skill point 2", LEVEL_HOVEN, 0x15, 39, 0, LONG_RANGE, 0),              // Whirlybirds
    SKILL("Gemlik: skill point", LEVEL_GEMLIK, 0x16, 40, MAGNE | SWING | TRESP | VISI, JUMP, 0), // Sitting Ducks
    SKILL("Oltanis: skill point 1", LEVEL_OLTANIS, 0x17, 44, GRIND | MAGNE | SWING, MEDIUM_RANGE, 0), // Shattered Glass
    SKILL("Oltanis: skill point 2", LEVEL_OLTANIS, 0x18, 44, VISI, 0, 0),                // Blast Em!
    SKILL("Kalebo III: skill point 1", LEVEL_KALEBO, 0x19, 49, GRIND, 0, 0),             // Heavy Traffic
    SKILL("Kalebo III: skill point 2", LEVEL_KALEBO, 0x1A, 49, HOVER | GRIND | SWING | ZOOM,
          MEDIUM_RANGE | BOMB, 0),                                                      // Magician
    SKILL("Drek's Fleet: skill point 1", LEVEL_FLEET, 0x1B, 52, HOLO | SWING, 0, 0),     // Sneaky
    SKILL("Drek's Fleet: skill point 2", LEVEL_FLEET, 0x1C, 52, HYDROPACK | O2, 0, 0),   // Careful Cruise
    SKILL("Veldin (return): skill point", LEVEL_VELDIN2, 0x1D, 54, MAGNE | THRUST | TRESP | HYDRO, 0, 0), // Going Commando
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
