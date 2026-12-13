/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: the places and what each needs (rando2.h).
 *
 * The rows are locations2.inc, which tools/rac2_logic.py makes from the Archipelago world for
 * Going Commando (ArchipelagoRAC2, from APRac2, MIT): its rules with First Person Mode Glitch In
 * Logic at No Glitches, the item randomizer having no glitch levels; RAC2_LOGIC.md lists them.
 * The places are its locations, every one and no other; each needs its planet's coordinates
 * (and what landing on Tabora and Aranos Prison takes), and the places that give coordinates are
 * rows of their own.
 *
 * Where the game gives each item, from the decompilation (rac2-decomp, NTSC-U v1.01): every call
 * of GiveInventoryItem (func_00288308) and every store into the owned bytes (0x1A7AF8 + id). The
 * givers that test their own item's owned byte before they give it are hook points of their own
 * (rac2.moby.*.update): the mod shows them their place's state in place of the owned byte while
 * their update runs (rac2.c).
 */
#include <stdio.h>

#include "rando2.h"

const r2_location r2_locations[] = {
#include "locations2.inc"
};
const size_t r2_location_count = sizeof r2_locations / sizeof r2_locations[0];

/* APRac2's level-1 weapons (Items.py LV1_WEAPONS) and their power: Balanced draws from power 5 and
 * under, Non-Broken under 10, Unrestricted from them all. */
const r2_weapon r2_start_weapons[] = {
    {R2_CLANK_ZAPPER, 0},    {R2_BOMB_GLOVE, 4},      {R2_VISIBOMB_GUN, 4},
    {R2_SHEEPINATOR, 4},     {R2_DECOY_GLOVE, 0},     {R2_TESLA_CLAW, 4},
    {R2_CHOPPER, 4},         {R2_PULSE_RIFLE, 5},     {R2_SEEKER_GUN, 5},
    {R2_HOVERBOMB_GUN, 9},   {R2_BLITZ_GUN, 4},       {R2_MINIROCKET_TUBE, 7},
    {R2_PLASMA_COIL, 8},     {R2_LAVA_GUN, 6},        {R2_LANCER, 3},
    {R2_SYNTHENOID, 7},      {R2_SPIDERBOT_GLOVE, 4}, {R2_BOUNCER, 8},
    {R2_MINITURRET_GLOVE, 5}, {R2_GRAVITY_BOMB, 3},   {R2_ZODIAC, 40},
    {R2_RYNO_II, 40},        {R2_SHIELD_CHARGER, 9},  {R2_WALLOPER, 4},
};
const size_t r2_start_weapon_count = sizeof r2_start_weapons / sizeof r2_start_weapons[0];

/* The launcher's save editor's names (save_edit_rac2.rs), by id; NULL for an id with none. */
static const char* const k_items[R2_ITEM_COUNT] = {
    [2] = "Heli-Pack",        [3] = "Thruster-Pack",     [4] = "Hydro-Pack",
    [5] = "Mapper",           [7] = "Armor Magnetizer",  [8] = "Levitator",
    [9] = "Clank Zapper",     [12] = "Bomb Glove",       [13] = "Swingshot",
    [14] = "Visibomb Gun",    [16] = "Sheepinator",      [17] = "Decoy Glove",
    [18] = "Tesla Claw",      [19] = "Gravity Boots",    [20] = "Grindboots",
    [21] = "Glider",          [22] = "Chopper",          [23] = "Pulse Rifle",
    [24] = "Seeker Gun",      [25] = "Hoverbomb Gun",    [26] = "Blitz Gun",
    [27] = "Minirocket Tube", [28] = "Plasma Coil",      [29] = "Lava Gun",
    [30] = "Lancer",          [31] = "Synthenoid",       [32] = "Spiderbot Glove",
    [36] = "Dynamo",          [37] = "Bouncer",          [38] = "Electrolyzer",
    [39] = "Thermanator",     [41] = "Miniturret Glove", [42] = "Gravity Bomb",
    [43] = "Zodiac",          [44] = "RYNO II",          [45] = "Shield Charger",
    [46] = "Tractor Beam",    [49] = "Qwark Statuette",  [50] = "Box Breaker",
    [51] = "Infiltrator",     [53] = "Walloper",         [54] = "Charge Boots",
    [55] = "Hypnomatic",
};

const char* r2_item_name(int item) {
    if (item < 0 || item >= R2_ITEM_COUNT || k_items[item] == NULL) {
        return "an item";
    }
    return k_items[item];
}

void r2_reward_name(r2_reward r, char* buf, size_t size) {
    switch (r.kind) {
        case R2R_ITEM:
            snprintf(buf, size, "%s", r2_item_name(r.value));
            break;
        case R2R_PLATINUM:
            snprintf(buf, size, "A Platinum Bolt");
            break;
        case R2R_BOLTS:
            snprintf(buf, size, "A Bolt Pack");
            break;
        case R2R_COORD:
            snprintf(buf, size, "%s Coordinates", r2_level_name(r.value));
            break;
        case R2R_NANOTECH:
            snprintf(buf, size, "A Nanotech Boost");
            break;
        case R2R_WRENCH:
            snprintf(buf, size, "An OmniWrench Upgrade");
            break;
        case R2R_PART:
            snprintf(buf, size, "A Hypnomatic Part");
            break;
        default:
            snprintf(buf, size, "nothing");
            break;
    }
}

static const char* const k_levels[R2_LEVEL_COUNT] = {
    "Aranos (tutorial)", "Oozla", "Maktar Nebula", "Endako", "Barlow", "Feltzin System", "Notak",
    "Siberius", "Tabora", "Dobbo", "Hrugis Cloud", "Joba", "Todano", "Boldan", "Aranos Prison",
    "Gorn", "Snivelak", "Smolg", "Damosel", "Grelbin", "Yeedil", NULL, "Dobbo Orbit",
    "Damosel Orbit", "Ship Shack", "Wupash Nebula", "Jamming Array", NULL, NULL, NULL,
    "Insomniac Museum",
};

const char* r2_level_name(int level) {
    if (level < 0 || level >= R2_LEVEL_COUNT || k_levels[level] == NULL) {
        return "a level";
    }
    return k_levels[level];
}
