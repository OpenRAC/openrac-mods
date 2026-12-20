// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Panda291's RAC1 APWorld (https://github.com/Panda291/Archipelago, game "Ratchet and Clank", from
// v0.3.2): its ids for this game's items and locations, beside this mod's own (ap_ids.h).
//
// The session speaks either world. For theirs, it keeps the server's ids as they are and turns them
// into this mod's at the edges: a check the game makes goes out as their location, an item of their
// game comes in as ours. Their world's numbers:
//   items      the game's item ids (2..35), Zoomerator..Ultra Nanotech 48..53, Progressive Pack 80,
//              a progressive weapon 82..91, Progressive Nanotech 95, the planets 100 + level,
//              skill points 200..229, gold bolts 261..301 (a pack of pack_size_gold_bolts), bolt
//              packs 302 and 400..426 (pack_size_bolts bolts), gold weapons 300 + the weapon
//   locations  1..134 (data/locations.py); the gold bolts' and skill points' as the PS3 client
//              (bordplate's Lawrence, mods/randomizer/Locations.lua) numbers them by slot and flag
// Their world has no location for the starting Bomb Glove: it gives the starting weapon (and the
// starting planet) as starting items.
#pragma once

#include <cstdint>
#include <map>

#include "ap_gold_weapons.h"
#include "ap_ids.h"
#include "ap_npc_infobots.h"
#include "ap_skills.h"

namespace ap::panda {

inline constexpr const char* kGame = "Ratchet and Clank";

// An item of their game none of this mod's stands for (a skill point): it gives nothing.
inline constexpr std::int64_t kNoItem = -1;

// A location of this mod's table, by its kind, level and key (ap_location_id's numbers).
constexpr std::int64_t loc(int kind, int level, int key) {
    return AP_BASE + AP_LOCATION_OFFSET + (std::int64_t(kind) << 16) + (std::int64_t(level) << 8) + key;
}

// Each of their locations as this mod's.
struct LocationPair {
    std::int64_t ours;
    int theirs;
};

inline const LocationPair kLocations[] = {
    // NPCs and infobots (the infobots' NPC checks, ap_npc_infobots.h).
    {loc(AP_NPC_KIND, LEVEL_NOVALIS, LEVEL_ARIDIA), 1},     // the plumber
    {loc(AP_NPC_KIND, LEVEL_NOVALIS, LEVEL_KERWAN), 2},     // the chairman
    {loc(LOC_INFOBOT, LEVEL_KERWAN, 3), 16},                // the robot train
    {loc(AP_NPC_KIND, LEVEL_EUDORA, LEVEL_BLARG), 21},      // the robot lieutenant
    {loc(AP_NPC_KIND, LEVEL_RILGAR, LEVEL_UMBRIS), 25},     // Qwark's bouncer
    {loc(AP_NPC_KIND, LEVEL_BLARG, LEVEL_RILGAR), 32},      // the warship
    {loc(AP_NPC_KIND, LEVEL_UMBRIS, LEVEL_BATALIA), 37},    // the Snagglebeast
    {loc(AP_NPC_KIND, LEVEL_BATALIA, LEVEL_GASPAR), 41},    // the deserter
    {loc(AP_NPC_KIND, LEVEL_BATALIA, LEVEL_ORXON), 42},     // the commando
    {loc(LOC_INFOBOT, LEVEL_ORXON, 2), 51},                 // Clank's infobot
    {loc(LOC_INFOBOT, LEVEL_ORXON, 4), 52},                 // Ratchet's infobot
    {loc(AP_NPC_KIND, LEVEL_HOVEN, LEVEL_GEMLIK), 64},      // the Planetbuster
    {loc(AP_NPC_KIND, LEVEL_GEMLIK, LEVEL_OLTANIS), 69},    // Qwark
    {loc(AP_NPC_KIND, LEVEL_OLTANIS, LEVEL_QUARTU), 72},    // Sam
    {loc(AP_NPC_KIND, LEVEL_QUARTU, LEVEL_KALEBO), 79},     // the giant Clank
    {loc(AP_NPC_KIND, LEVEL_QUARTU, LEVEL_FLEET), 81},      // Clank's mother
    {loc(LOC_INFOBOT, LEVEL_FLEET, 3), 88},                 // the flagship

    // The items NPCs and pickups give.
    {loc(LOC_GIVE, LEVEL_ARIDIA, ITEM_HOVERBOARD), 7},
    {loc(LOC_GIVE, LEVEL_ARIDIA, ITEM_TRESPASSER), 8},
    {loc(LOC_GIVE, LEVEL_ARIDIA, ITEM_SONIC_SUMMONER), 9},
    {loc(LOC_GIVE, LEVEL_KERWAN, ITEM_SWINGSHOT), 14},
    {loc(LOC_GIVE, LEVEL_KERWAN, ITEM_HELI_PACK), 15},
    {loc(LOC_GIVE, LEVEL_EUDORA, ITEM_SUCK_CANNON), 22},
    {loc(LOC_GIVE, LEVEL_RILGAR, ITEM_RYNO), 28},
    {loc(LOC_GIVE, LEVEL_BLARG, ITEM_HYDRODISPLACER), 31},
    {loc(LOC_GIVE, LEVEL_BLARG, ITEM_GRINDBOOTS), 33},
    {loc(LOC_GIVE, LEVEL_BATALIA, ITEM_METAL_DETECTOR), 43},
    {loc(LOC_GIVE, LEVEL_GASPAR, ITEM_PILOTS_HELMET), 47},
    {loc(LOC_GIVE, LEVEL_ORXON, ITEM_MAGNEBOOTS), 53},
    {loc(LOC_GIVE, LEVEL_POKITARU, ITEM_O2_MASK), 59},
    {loc(LOC_GIVE, LEVEL_POKITARU, ITEM_THRUSTER_PACK), 61},
    {loc(LOC_GIVE, LEVEL_HOVEN, ITEM_HYDRO_PACK), 65},
    {loc(LOC_GIVE, LEVEL_OLTANIS, ITEM_PDA), 73},
    {loc(LOC_GIVE, LEVEL_OLTANIS, ITEM_MORPH_O_RAY), 74},
    {loc(LOC_GIVE, LEVEL_QUARTU, ITEM_BOLT_GRABBER), 80},
    {loc(LOC_GIVE, LEVEL_KALEBO, ITEM_HOLOGUISE), 84},
    {loc(LOC_GIVE, LEVEL_KALEBO, ITEM_MAP_O_MATIC), 85},

    // The vendors' weapons.
    {loc(LOC_VENDOR, LEVEL_NOVALIS, ITEM_PYROCITOR), 3},
    {loc(LOC_VENDOR, LEVEL_KERWAN, ITEM_BLASTER), 17},
    {loc(LOC_VENDOR, LEVEL_EUDORA, ITEM_GLOVE_OF_DOOM), 23},
    {loc(LOC_VENDOR, LEVEL_RILGAR, ITEM_MINE_GLOVE), 27},
    {loc(LOC_VENDOR, LEVEL_BLARG, ITEM_TAUNTER), 34},
    {loc(LOC_VENDOR, LEVEL_BATALIA, ITEM_DEVASTATOR), 40},
    {loc(LOC_VENDOR, LEVEL_GASPAR, ITEM_WALLOPER), 46},
    {loc(LOC_VENDOR, LEVEL_ORXON, ITEM_VISIBOMB), 50},
    {loc(LOC_VENDOR, LEVEL_POKITARU, ITEM_DECOY_GLOVE), 58},
    {loc(LOC_VENDOR, LEVEL_HOVEN, ITEM_DRONE_DEVICE), 63},
    {loc(LOC_VENDOR, LEVEL_OLTANIS, ITEM_TESLA_CLAW), 71},

    // The Items menu's rewards and the Persuader.
    {loc(LOC_SPECIAL, LEVEL_RILGAR, SPECIAL_ZOOMERATOR), 26},
    {loc(LOC_SPECIAL, LEVEL_ORXON, SPECIAL_PREMIUM_NANOTECH), 54},
    {loc(LOC_SPECIAL, LEVEL_ORXON, SPECIAL_ULTRA_NANOTECH), 55},
    {loc(LOC_SPECIAL, LEVEL_POKITARU, 5), 60},
    {loc(LOC_SPECIAL, LEVEL_HOVEN, SPECIAL_RARITANIUM), 66},
    {loc(LOC_SPECIAL, LEVEL_FLEET, SPECIAL_CODEBOT), 89},

    // The gold bolts, by slot (Lawrence's boltLocation).
    {loc(LOC_GOLD, LEVEL_NOVALIS, 0), 4}, {loc(LOC_GOLD, LEVEL_NOVALIS, 1), 6},
    {loc(LOC_GOLD, LEVEL_NOVALIS, 2), 5},
    {loc(LOC_GOLD, LEVEL_ARIDIA, 0), 13}, {loc(LOC_GOLD, LEVEL_ARIDIA, 1), 11},
    {loc(LOC_GOLD, LEVEL_ARIDIA, 2), 12}, {loc(LOC_GOLD, LEVEL_ARIDIA, 3), 10},
    {loc(LOC_GOLD, LEVEL_KERWAN, 0), 18}, {loc(LOC_GOLD, LEVEL_KERWAN, 1), 20},
    {loc(LOC_GOLD, LEVEL_KERWAN, 2), 19},
    {loc(LOC_GOLD, LEVEL_EUDORA, 0), 24},
    {loc(LOC_GOLD, LEVEL_RILGAR, 0), 29}, {loc(LOC_GOLD, LEVEL_RILGAR, 1), 30},
    {loc(LOC_GOLD, LEVEL_BLARG, 0), 35}, {loc(LOC_GOLD, LEVEL_BLARG, 1), 36},
    {loc(LOC_GOLD, LEVEL_UMBRIS, 0), 39}, {loc(LOC_GOLD, LEVEL_UMBRIS, 1), 38},
    {loc(LOC_GOLD, LEVEL_BATALIA, 0), 44}, {loc(LOC_GOLD, LEVEL_BATALIA, 1), 45},
    {loc(LOC_GOLD, LEVEL_GASPAR, 0), 49}, {loc(LOC_GOLD, LEVEL_GASPAR, 1), 48},
    {loc(LOC_GOLD, LEVEL_ORXON, 0), 57}, {loc(LOC_GOLD, LEVEL_ORXON, 1), 56},
    {loc(LOC_GOLD, LEVEL_POKITARU, 0), 62},
    {loc(LOC_GOLD, LEVEL_HOVEN, 0), 68}, {loc(LOC_GOLD, LEVEL_HOVEN, 1), 67},
    {loc(LOC_GOLD, LEVEL_GEMLIK, 0), 70},
    {loc(LOC_GOLD, LEVEL_OLTANIS, 0), 78}, {loc(LOC_GOLD, LEVEL_OLTANIS, 1), 75},
    {loc(LOC_GOLD, LEVEL_OLTANIS, 2), 76}, {loc(LOC_GOLD, LEVEL_OLTANIS, 3), 77},
    {loc(LOC_GOLD, LEVEL_QUARTU, 0), 82}, {loc(LOC_GOLD, LEVEL_QUARTU, 1), 83},
    {loc(LOC_GOLD, LEVEL_KALEBO, 0), 87}, {loc(LOC_GOLD, LEVEL_KALEBO, 1), 86},
    {loc(LOC_GOLD, LEVEL_FLEET, 0), 90}, {loc(LOC_GOLD, LEVEL_FLEET, 1), 91},
    {loc(LOC_GOLD, LEVEL_VELDIN2, 0), 92}, {loc(LOC_GOLD, LEVEL_VELDIN2, 1), 93},
    {loc(LOC_GOLD, LEVEL_VELDIN2, 2), 94},

    // Novalis's gold weapons, by the weapon (ap_gold_weapons.h).
    {ap_gold_case_id(ITEM_BOMB_GLOVE), 95},
    {ap_gold_case_id(ITEM_PYROCITOR), 96},
    {ap_gold_case_id(ITEM_BLASTER), 97},
    {ap_gold_case_id(ITEM_GLOVE_OF_DOOM), 98},
    {ap_gold_case_id(ITEM_SUCK_CANNON), 99},
    {ap_gold_case_id(ITEM_TESLA_CLAW), 100},
    {ap_gold_case_id(ITEM_DEVASTATOR), 101},
    {ap_gold_case_id(ITEM_MINE_GLOVE), 102},
    {ap_gold_case_id(ITEM_MORPH_O_RAY), 103},
    {ap_gold_case_id(ITEM_DECOY_GLOVE), 104},
};

inline constexpr int kLocationCount = int(sizeof kLocations / sizeof kLocations[0]) + AP_SKILL_POINT_COUNT;

// Their location for one of this mod's, -1 for none (the starting Bomb Glove). A skill point is
// 105 + its flag.
inline std::int64_t location_out(std::int64_t ours) {
    if (ap_id_is_skill(ours)) {
        const int flag = int((ours - AP_BASE - AP_LOCATION_OFFSET) & 0xFF);
        return flag < AP_SKILL_POINT_COUNT ? 105 + flag : -1;
    }
    static const std::map<std::int64_t, int> table = [] {
        std::map<std::int64_t, int> m;
        for (const LocationPair& p : kLocations) m[p.ours] = p.theirs;
        return m;
    }();
    const auto it = table.find(ours);
    return it != table.end() ? it->second : -1;
}

// This mod's location for one of theirs, -1 for none.
inline std::int64_t location_in(std::int64_t theirs) {
    if (theirs >= 105 && theirs < 105 + AP_SKILL_POINT_COUNT) {
        const int flag = int(theirs - 105);
        for (int i = 0; i < AP_SKILL_POINT_COUNT; ++i) {
            if (k_ap_skill_points[i].flag == flag) {
                return ap_skill_location_id(k_ap_skill_points[i].level, flag);
            }
        }
        return -1;
    }
    for (const LocationPair& p : kLocations) {
        if (p.theirs == theirs) return p.ours;
    }
    return -1;
}

// This mod's item for one of theirs, kNoItem for one that gives nothing here.
inline std::int64_t item_in(std::int64_t theirs) {
    static const int kProgressive[] = {ITEM_SUCK_CANNON, ITEM_BOMB_GLOVE, ITEM_DEVASTATOR, ITEM_BLASTER,
                                       ITEM_PYROCITOR, ITEM_MINE_GLOVE, ITEM_TESLA_CLAW,
                                       ITEM_GLOVE_OF_DOOM, ITEM_MORPH_O_RAY, ITEM_DECOY_GLOVE};
    if ((theirs >= ITEM_HELI_PACK && theirs <= ITEM_PILOTS_HELMET)
        || (theirs >= ITEM_SUCK_CANNON && theirs <= ITEM_PERSUADER)) {
        return AP_BASE + theirs;
    }
    switch (theirs) {
        case 48: return AP_BASE + AP_SPECIAL_OFFSET + SPECIAL_ZOOMERATOR;
        case 49: return AP_BASE + AP_SPECIAL_OFFSET + SPECIAL_RARITANIUM;
        case 50: return AP_BASE + AP_SPECIAL_OFFSET + SPECIAL_CODEBOT;
        case 52: return AP_BASE + AP_SPECIAL_OFFSET + SPECIAL_PREMIUM_NANOTECH;
        case 53: return AP_BASE + AP_SPECIAL_OFFSET + SPECIAL_ULTRA_NANOTECH;
        case 80: return AP_PROGRESSIVE_PACK;
        case 95: return AP_PROGRESSIVE_NANOTECH;
        case 302: return AP_BOLT_PACK;
        default: break;
    }
    if (theirs >= 82 && theirs <= 91) return AP_PROGRESSIVE_WEAPON + kProgressive[theirs - 82];
    if (theirs > 100 && theirs < 100 + LEVEL_COUNT) return AP_BASE + AP_PLANET_OFFSET + (theirs - 100);
    // A gold bolt item is always the one of pack_size_gold_bolts (their world makes no other).
    if (theirs >= 261 && theirs <= 301) return AP_BASE + AP_GOLD_BOLT_OFFSET;
    if (theirs > 300 && theirs < 300 + RANDO_ITEM_COUNT && ap_gold_weapon_index(int(theirs - 300)) >= 0) {
        return AP_BASE + AP_GOLD_WEAPON_OFFSET + (theirs - 300);
    }
    // A bolt pack is always the one of pack_size_bolts (their filler).
    if (theirs >= 400 && theirs <= 426) return AP_BOLT_PACK;
    return kNoItem;
}

}  // namespace ap::panda
