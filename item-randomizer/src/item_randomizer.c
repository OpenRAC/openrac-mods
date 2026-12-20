/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Ratchet & Clank: the item randomizer, a mod of OpenRAC's native port (README.md). At load it
 * reads its settings, makes the seed's placement (solver.c) and writes the spoiler log; in play it
 * gives each location's reward in place of the game's.
 *
 * How the game is changed, and only where a location is shuffled:
 *
 *   - Item_Give (GiveItem): the game gives item X at X's own place (an NPC, a pickup, a vendor
 *     purchase, the starting Bomb Glove). The mod gives that location's reward instead and marks
 *     the location had: X's "obtained" byte, which the game's pickups test before they appear and
 *     which the save keeps. A reward that is an item Y is given by GiveItem itself (owned, its
 *     ammo, quick select), with Y's obtained byte put back as it was, so that it stays Y's own
 *     location's, the vendor's stock and the banner as they were.
 *   - What the player sees: a level's text has only that level's items, so GiveItem's banner would
 *     read "Paradox! This message does not exist" for most rewards, and the game's own banner for
 *     X follows it. The mod writes the banner's text itself, from the names every level has, once
 *     the player is in control, and holds it there for a few ticks over the game's. Help_Request:
 *     the tutorial of X is left out when X was not given.
 *   - Equipping: a reward goes where it would on its own: never the Hydro-Pack (which takes the
 *     place of the pack on the hero's back), nothing while Clank plays.
 *   - A vendor purchase: the buy dialog then takes the entry's item as the weapon bought, whose
 *     demo plays as the menu closes and which the hero is handed; the mod makes that the reward
 *     when it is a vendor weapon (else the one bought before), never the slot's weapon.
 *   - Seven places test "owned" instead of "obtained" before they give or go on (Helga and the
 *     robot Qwark who starts her course, Big Al, Bob, Edwina, the Pilot's Helmet's pickup and the
 *     O2 Mask's second pickup), and the starting Bomb Glove does too: while their update runs, the
 *     mod shows the game their item's owned byte as the location's had state, and puts the real one
 *     back after. A player who has the Swingshot from elsewhere still meets Helga.
 *   - Moby_Infobot_Update and Planet_Unlock: the same for an infobot, whose test is its planet's
 *     flag and whose had state is its trigger slot (set by the game right after it unlocks).
 *   - Orxon: a landing with the O2 Mask starts Ratchet, and only one without it starts Clank's
 *     part, which holds two locations. Until that part is done, Ship_InitTransition and class 22's
 *     update, the two that decide, are shown no O2 Mask.
 *   - GoldBolts_CountCollected: with gold bolts shuffled, the count the pause screen shows and the
 *     gold weapons spend is the gold bolt rewards had, not the gold bolt places visited.
 *   - Vendor_BuildItemList: the vendor's stock as the menu sees it is the slots not yet bought
 *     for sale, a bought slot as its reward's ammo, and the weapons owned as ammo; after a
 *     purchase the cursor stays on the list and the menu shows the entry now under it.
 *     Ammo_ChooseDrop: all owned ammo weapons, so that a crate drops ammo for a weapon owned out of its
 *     level's order. Vendor_MenuUpdate: the line above the picture names what a slot holds.
 *   - Vendor_InitLevelStock: with the starting gear shuffled, the Bomb Glove the game puts in the
 *     stock and as the double tap's weapon is taken out again when the reward was another.
 *   - Each level's start: every location had holds its reward: a gold bolt's autosave is written
 *     in the update that picks it up, before the check below can give the reward, so a save can
 *     hold a place had without what it gave.
 *   - Each tick (on_frame), a location the game marked had another way (a gold bolt picked up, a
 *     route that writes the bytes itself) gets its reward then.
 *
 * The settings (openrac-mod.json; config.c turns them into the placement's settings):
 *
 *   - seed: a seed code (it carries the other settings, which are then ignored) or any word (its
 *     hash is the seed); blank rolls a random seed once and remembers it in seed.txt;
 *   - difficulty ("Logic"): relaxed, standard or expert, what a place is taken to need (solver.c);
 *   - shuffle_gadgets, shuffle_weapons: the items NPCs and pickups give, as two pools;
 *   - shuffle_vendor: the Gadgetron vendor's weapons are slots that give other rewards;
 *   - shuffle_gold_bolts: gold bolts join the pool, so one may hold a gadget and a gadget's place
 *     may hold a gold bolt;
 *   - shuffle_infobots: the planets' coordinates the infobots give join the pool;
 *   - starting_weapons: vanilla keeps the start's Bomb Glove, as in the game; shuffled shuffles
 *     it too; non_broken and unrestricted give the start a weapon drawn from the seed (rando.h);
 *   - spoiler_log: write where everything is, and a way through, to the mod's data folder;
 *   - vendor_hints: the line above the picture names what a vendor slot holds.
 *
 * Nothing of the mod's goes into a save but its seed's tag: what is had is the game's own bytes,
 * and the placement comes from the seed. A save made with the mod belongs to its seed; with the
 * mod off the game is the console's.
 *
 * New games only (the setting new_game_only, on by default): the mod changes a game only when it
 * carries this seed's tag, in chunk 24 of the save (a word the save table lists and no code of the
 * disc reads or writes: discs.h), so a playthrough started without it is never randomized partway.
 * New Game (Save_NewGame, rac1.save.new_game) restores the disc's starting save and then gets the
 * tag; challenge mode's start, which runs New Game inside it, keeps the tag the game had (or none).
 * A save loaded brings its own. Without the tag every hook hands the game its own routine; the log
 * says why, once. With the setting off a game with no tag is taken over from where it is.
 *
 * In a party (multiplayer's README, Mods in a party) the host's seed counts: this game publishes its
 * seed code (it carries the settings), and in a member's game the same mod takes it and plays that
 * placement until the party goes. What a party shares is passed on as it is: while
 * party_replaying() says so, GiveItem and UnlockPlanet give what is named, and the location that
 * holds it is had here too, since the placement is the same and the player who found it has its
 * reward: nobody pays for it twice.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "config.h"
#include "discs.h"
#include "hooks.h"
#include "mod.h"
#include "openrac/openrac_mod.h"
#include "paths.h"
#include "rando.h"
#include "gold_save_api.h"
#include "reward_api.h"
#include "reward_pools.h"

/* ---- constants ---- */

/* The game's addresses of the globals this mod reads and writes are per disc, in discs.h (each
 * `(seen in game code)`: the decompilation's globals, named in their comments there). What is
 * below is the shape of the game's tables those addresses point at. */

/* Each level has this many trigger slots, 0xFF once done (D_0014C150; seen in game code). */
#define TRIGGER_SLOTS 16

/* The value of a trigger slot that is done (SetLevelTriggerDone; seen in game code). */
#define TRIGGER_DONE 0xFF

/* Each level has this many gold bolt bytes (D_0014BFC0; seen in game code). */
#define GOLD_BOLT_SLOTS 4

/* The most gold bolts the count hook reports: the count is clamped to this (assumed). */
#define MAX_GOLD_BOLTS 40

/* The vendor's stock ends with this byte (D_0015EED0; seen in game code). */
#define STOCK_END 0xFF

/* In a stock byte: the item's ammo is listed, not the item (VendorBuildItemList; seen in game
 * code). The low bits are the item's id. */
#define STOCK_AMMO 0x40
#define STOCK_ITEM 0x3F

/* A vendor menu entry's ammo field: after its item (VendorBuildItemList; seen in game code). */
#define VENDOR_ENTRY_AMMO 4

/* The bytes of an i32 in game memory (the game's int is 32 bits). */
#define I32_BYTES 4

/* How long a reward's banner shows, and for how many ticks it is written again over what the
 * game's own update does next (an infobot's last state comes up to three ticks after its scene;
 * assumed). */
#define NOTICE_TICKS 240
#define NOTICE_HOLD 6
/* Rewards waiting for their banner, at most: more than a tick's or a scene's worth (assumed). */
#define NOTICE_QUEUE 8
/* The game's marks around a word in a banner: highlighted, and back (gameplay's text). */
#define TEXT_HIGHLIGHT 0x0C
#define TEXT_NORMAL 0x08
/* The banner's text at most: a line of the game's box, for what a name takes (assumed). */
#define BANNER_TEXT_SIZE 96

/* The line above the picture over the vendor. */
#define HINT_SIZE 96

/* How many bytes the game is shown otherwise at once, at most (assumed: an infobot's planet flag
 * and the start's Bomb Glove are the deepest nesting). */
#define MAX_SWAPS 4

/* Twelve letters and digits make a seed code (rando.h's RANDO_CODE_SIZE: "XXXX-XXXX-XXXX"). */
#define CODE_CHARS 12

/* Room for the mod's data folder and a file's path in it, and for the spoiler log's text. */
#define DIR_SIZE 1024
#define PATH_SIZE 1200
#define SPOILER_SIZE (64 * 1024)

/* The mod's version (mod.h): the spoiler log names it. */
#define MOD_VERSION ITEM_RANDOMIZER_VERSION

/* ---- types ---- */

/* A byte the game is shown otherwise, with its real value kept. */
typedef struct swap {
    uint8_t* at;  /* the byte in game memory */
    uint8_t real; /* its value while the swap is not showing */
    int location; /* the location whose had state it shows; -1 for none: it shows 0 */
} swap;

/* ---- state ---- */

/* All of this is touched only from the OpenRAC callbacks below (load, the hooks and the frame
 * callback), which the port runs one at a time on the game's thread (assumed). */

/* The port's API, this mod's handle, the disc it runs on and the placement it plays. */
static const openrac_api* s_api;
static openrac_mod* s_mod;
static const rando_disc* s_disc;
static rando_plan s_plan;
static int s_npc_running = -1;
static int s_gold_case = -1;
/* Optional presentation callback; gameplay does not depend on renderer support. */
static int (*s_gold_case_present)(int, uint32_t);
static uint8_t s_gold_real_upgrade;
static int acquisition_infobot(uint32_t moby, int row);
static int acquisition_npc_infobot(uint32_t moby, int row);
static void acquisition_run(uint32_t moby, void (*original)(uint32_t));
static void acquisition_item(int row);
static int acquisition_vendor(int row);
static int acquisition_case(int base, uint32_t moby);

/* The seed's code ("XXXX-XXXX-XXXX"), for the log and the spoiler's file name. */
static char s_code[RANDO_CODE_SIZE];

/* The placement this game's own settings gave, for when a party's host's is over. */
static rando_settings s_own_settings;
static int s_following;

/* Each location's index by its key: the item id (LOC_GIVE, LOC_VENDOR, LOC_START), the level and
 * mission (LOC_INFOBOT); -1 for none or not shuffled. Gold bolts are found by the check each tick. */
static int s_by_item[RANDO_ITEM_COUNT];
static int s_by_infobot[LEVEL_COUNT][TRIGGER_SLOTS];

/* Each location's had state as the last tick saw it (the check each tick). */
static uint8_t s_seen[RANDO_MAX_LOCATIONS];

/* The bytes the game is shown otherwise right now, a stack, and how many there are. */
static swap s_swaps[MAX_SWAPS];
static int s_swap_count;

/* A purchase whose list the vendor builds next (build_item_list): the slot's item, -1 for none. */
static int s_bought = -1;

/* Rewards whose banner is still to show, oldest first, and the one showing: how many ticks it still
 * goes on being written (NOTICE_HOLD) and its text. */
static rando_reward s_notices[NOTICE_QUEUE];
static int s_notice_count;
static int s_notice_hold;
static char s_notice_text[BANNER_TEXT_SIZE];

/* Whether the line over the vendor shows, and whether the setting allows it. */
static int s_hint_showing;
static int s_vendor_hints;

/* The infobot whose update is running, and the location it is; -1 for none. */
static int s_infobot = -1;

/* What each hook point goes on to: the game's own function. */
static openrac_rac1_Item_Give s_item_give;
static openrac_rac1_Planet_Unlock s_planet_unlock;
static openrac_rac1_Vendor_InitLevelStock s_init_level_stock;
static openrac_rac1_Vendor_BuildItemList s_build_item_list;
static openrac_rac1_GoldBolts_CountCollected s_count_gold_bolts;
static openrac_rac1_Moby_Infobot_Update s_infobot_update;
static openrac_rac1_Moby_PilotsHelmet_Update s_helmet_update;
static openrac_rac1_Moby_Helga_Update s_helga_update;
static openrac_rac1_Moby_BigAl_Update s_big_al_update;
static openrac_rac1_Moby_Bob_Update s_bob_update;
static openrac_rac1_Moby_Edwina_Update s_edwina_update;
static openrac_rac1_Moby_RobotQwark_Update s_robot_qwark_update;
static openrac_rac1_Moby_Class23_Update s_o2_pickup_update;
static openrac_rac1_Moby_Class22_Update s_orxon_start_update;
static openrac_rac1_Ammo_ChooseDrop s_choose_drop;
static openrac_rac1_Vendor_MenuUpdate s_vendor_menu_update;
static openrac_rac1_Vendor_OpenMenu s_open_vendor_menu;
static openrac_rac1_Help_Request s_help_request;
static openrac_rac1_Ship_InitTransition s_ship_transition;
static item_randomizer_Save_NewGame s_new_game;
static item_randomizer_Save_NewGamePlus s_new_game_plus;

/* New games only: the setting, this game's own seed's tag (a party's host's aside), whether
 * challenge mode's start is running, and what the log last said of which tag (GATE_*, -1 none). */
static int s_new_game_only;
static int s_start_in_new_game_plus;
/* Bolts (Panda291's options): a bolt pack's bolts, and how many times a bolt picked up counts (one
 * the Metal Detector dug up, metal; any other, bolt). 1 is the game's own. */
static int s_bolt_pack;
static int s_bolt_multiplier = 1;
static int s_metal_multiplier = 1;
static openrac_rac1_Moby_CollectBolt s_collect_bolt;
static uint32_t s_own_tag;
static int s_in_new_game_plus;
static int s_told = -1;
static uint32_t s_told_tag;

/* The game's text of a message id (a game address), null when this disc's build has none by that
 * name. */
static uint32_t (*s_msg_string)(int32_t id);

/* ---- game memory ---- */

/* The host address of a global of the game at the address given (relocated as the port does). */
static uint8_t* byte_at(uint32_t address) {
    return (uint8_t*)OPENRAC_G(s_api, s_api->relocate_data(address));
}

/* A 32-bit integer in game memory at a game address. */
static int32_t i32_at(openrac_gaddr a) {
    int32_t v;
    memcpy(&v, OPENRAC_G(s_api, a), I32_BYTES);
    return v;
}

/* Stores a 32-bit integer in game memory at a game address. */
static void put_i32(openrac_gaddr a, int32_t v) {
    memcpy(OPENRAC_G(s_api, a), &v, I32_BYTES);
}

/* A level program's global, by level 0's address (the vendor's menu is in each level's). */
static uint8_t* level_byte_at(uint32_t address) {
    return (uint8_t*)OPENRAC_G(s_api, s_api->relocate_level_data(0, address));
}

/* Whether this tick's game has Clank playing, not Ratchet. */
static int clank_playing(void) {
    return *byte_at(s_disc->hero_clank) != 0;
}

/* A 32-bit integer at a host pointer (an entry of the vendor's menu). */
static int32_t get32(const uint8_t* p) {
    int32_t v;
    memcpy(&v, p, I32_BYTES);
    return v;
}

/* Stores a 32-bit integer at a host pointer. */
static void set32(uint8_t* p, int32_t v) {
    memcpy(p, &v, I32_BYTES);
}

/* The level the game has loaded (only meaningful while one is). */
static int current_level(void) {
    int32_t v;
    memcpy(&v, byte_at(s_disc->level), I32_BYTES);
    return v;
}

/* The "owned" byte of an item: nonzero when the hero has it. */
static uint8_t* owned(int item) {
    return byte_at(s_disc->owned + (uint32_t)item);
}

/* The "obtained" byte of an item: nonzero once the item's own place has given it. */
static uint8_t* obtained(int item) {
    return byte_at(s_disc->obtained + (uint32_t)item);
}

/* The unlocked flag of a planet. */
static uint8_t* planet_flag(int planet) {
    return byte_at(s_disc->planets + (uint32_t)planet);
}

/* UnlockPlanet appends the destination to the ship's map list; don't append duplicates. */
static void unlock_planet_once(int32_t planet) {
    if (planet < 0 || planet >= RANDO_PLANET_COUNT || *planet_flag(planet)) {
        return;
    }
    s_planet_unlock(planet);
}

/* A level's trigger slot. */
static uint8_t* trigger(int level, int mission) {
    return byte_at(
        s_disc->triggers + (uint32_t)mission + (uint32_t)level * (uint32_t)TRIGGER_SLOTS
    );
}

/* A gold bolt's byte. */
static uint8_t* gold_bolt(int level, int slot) {
    return byte_at(
        s_disc->gold_bolts + (uint32_t)level * (uint32_t)GOLD_BOLT_SLOTS + (uint32_t)slot
    );
}

/* The bolt count (gBolts; PAL D_0015EE98, NTSC-U D_0015ED98), and the most the game shows. */
#define BOLTS_MAX 9999999

static uint8_t* bolt_count(void) {
    return byte_at(strcmp(s_disc->version, "pal") == 0 ? 0x15EE98u : 0x15ED98u);
}

/* Adds bolts to the count, within what the game shows. */
static void add_bolts(int64_t bolts) {
    uint8_t* count = bolt_count();
    const int64_t total = (int64_t)get32(count) + bolts;
    set32(count, (int32_t)(total > BOLTS_MAX ? BOLTS_MAX : total < 0 ? 0 : total));
}

/* A skill point's flag (gSkillPoints: D_0013D510 on PAL, D_0013D408 on NTSC-U). */
static uint8_t* skill_flag(int flag) {
    return byte_at((strcmp(s_disc->version, "pal") == 0 ? 0x0013D510u : 0x0013D408u) + (uint32_t)flag);
}

/* Whether a level of the story is loaded: the levels past it are left as the game has them
 * (RANDO_LAST_LEVEL). */
static int playing_level(void) {
    const int level = s_api->loaded_level() >= 0 ? current_level() : -1;
    return level >= 0 && level <= RANDO_LAST_LEVEL;
}

static int play_phase(uint32_t* loads) {
    openrac_play_status status = {0};
    status.size = sizeof status;
    if (s_api->play_status(&status) != OPENRAC_HOOK_OK) return OPENRAC_PLAY_NONE;
    if (loads) *loads = status.loads;
    return status.phase;
}

/* ---- locations ---- */

static int had(int location);

#include "reward_state.inc"
#define MENU_ITEMS_EXTERNAL_STATE
#include "menu_items_runtime.inc"

/* Whether the location has been had, by the game's own bytes (rando.h says which for each kind). */
static int had(int location) {
    const int extra = extra_row(location);
    if (extra >= 0) {
        return (saved_checks() >> extra) & 1u;
    }
    const rando_location* l = &rando_locations[location];

    // Each kind of location keeps its had state in its own game byte.
    switch (l->kind) {
        case LOC_SPECIAL:
            return menu_mode()==1 ? menu_had(l->key)
                : (l->key==5 ? *owned(ITEM_PERSUADER)!=0 : *menu_owned(l->key)!=0);
        case LOC_GIVE:
        case LOC_VENDOR:
        case LOC_START:
            return *obtained(l->key) != 0;
        case LOC_INFOBOT:
            return *trigger(l->level, l->key) == TRIGGER_DONE;
        case LOC_GOLD:
            return *gold_bolt(l->level, l->key) != 0;
        case LOC_SKILL:
            return *skill_flag(l->key) != 0;
        default:
            return 0;
    }
}

/* Marks the location had in the game's own byte, as the game would. */
static void set_had(int location) {
    const int extra = extra_row(location);
    if (extra >= 0) {
        save_checks(saved_checks() | (1u << extra));
        return;
    }
    const rando_location* l = &rando_locations[location];

    // Each kind of location keeps its had state in its own game byte.
    switch (l->kind) {
        case LOC_SPECIAL:
            s_menu_checks |= 1u << l->key; menu_store();
            break;
        case LOC_GIVE:
        case LOC_VENDOR:
        case LOC_START:
            *obtained(l->key) = 1;
            break;
        case LOC_INFOBOT:
            *trigger(l->level, l->key) = TRIGGER_DONE;
            break;
        case LOC_GOLD:
            *gold_bolt(l->level, l->key) = 1;
            break;
        case LOC_SKILL:
            *skill_flag(l->key) = 1;
            break;
        default:
            break;
    }
}

static int held(rando_reward r);

/* How many places holding this progressive reward have been had. */
static int progressive_had(rando_reward r) {
    int n = 0;
    for (size_t i = 0; i < rando_location_count; ++i) {
        n += s_plan.shuffled[i] && s_plan.reward[i].kind == r.kind && s_plan.reward[i].value == r.value
             && had((int)i);
    }
    return n;
}

/* What a progressive reward gives now: the first of its set the player does not hold, else its
 * last. Any other reward is itself. */
static rando_reward progressive_next(rando_reward r) {
    if (r.kind != REWARD_PROGRESSIVE) return r;
    const int size = rando_progressive_size(r);
    rando_reward step = r;
    for (int c = 1; c <= size; ++c) {
        step = rando_progressive_step(&s_plan, r, c);
        if (!held(step)) break;
    }
    return step;
}

/* Whether the reward is the player's already (a gold bolt is counted, never held; a bolt pack is
 * spent; a progressive reward is held when the first of its set as many as its places had are). */
static int held(rando_reward r) {
    if (r.kind == REWARD_PROGRESSIVE) {
        const int n = progressive_had(r);
        for (int c = 1; c <= n && c <= rando_progressive_size(r); ++c) {
            if (!held(rando_progressive_step(&s_plan, r, c))) return 0;
        }
        return 1;
    }
    // A held item is owned, a held planet is unlocked.
    if (r.kind == REWARD_GOLD_WEAPON) {
        // With progressive_weapons vanilla a gold weapon is the upgrade alone.
        return (*owned(r.value) || s_plan.settings.progressive_weapons == RANDO_PROGRESSIVE_WEAPONS_VANILLA)
               && *gold_owned(r.value);
    }
    switch (r.kind) {
        case REWARD_SPECIAL:
            return menu_special_held(r.value);
        case REWARD_ITEM:
            return *owned(r.value) != 0;
        case REWARD_PLANET:
            return *planet_flag(r.value) != 0;
        default:
            return 0;
    }
}

/* The vendor slot of item, when the vendor's weapons are shuffled; -1 for none. */
static int vendor_slot(int item) {
    const int location = item >= 0 && item < RANDO_ITEM_COUNT ? s_by_item[item] : -1;
    return location >= 0 && rando_locations[location].kind == LOC_VENDOR ? location : -1;
}

/* Whether the vendor sells item in the game (logic.c's vendor slots, shuffled or not). */
static int sold_by_vendor(int item) {
    // Look through the table for a vendor row of this item.
    for (size_t i = 0; i < rando_location_count; ++i) {
        // A vendor row whose item it is.
        if (rando_locations[i].kind == LOC_VENDOR && rando_locations[i].key == item) {
            return 1;
        }
    }

    return 0;
}

/* Whether item is some had location's reward. */
static int received(int item) {
    // Look through the placement for a had location that gave this item.
    for (size_t i = 0; i < rando_location_count; ++i) {
        // A shuffled location that gives this item and has been had.
        if (s_plan.shuffled[i]
            && (s_plan.reward[i].kind == REWARD_ITEM || s_plan.reward[i].kind == REWARD_GOLD_WEAPON)
            && s_plan.reward[i].value == item && had((int)i)) {
            return 1;
        }
    }

    return 0;
}

/* ---- the game's bytes shown otherwise while one of its routines runs ---- */

/* Shows the game a byte as the location's had state, keeping its real value to restore with
 * swap_pop. At most MAX_SWAPS are pushed at once. */
static void swap_push(uint8_t* at, int location) {
    swap* w = &s_swaps[s_swap_count++];
    w->at = at;
    w->real = *at;
    w->location = location;
    *at = location == -2 ? 1 : location >= 0 ? (uint8_t)had(location) : 0;
}

/* Puts the most recent swap's real value back and drops it. */
static void swap_pop(void) {
    swap* w = &s_swaps[--s_swap_count];
    *w->at = w->real;
}

/* The real bytes back while the game's GiveItem or UnlockPlanet runs for a reward... */
static void swaps_suspend(void) {
    // Back to front, so each swap's real value is restored in the reverse of the order it was pushed.
    for (int i = s_swap_count - 1; i >= 0; --i) {
        *s_swaps[i].at = s_swaps[i].real;
    }
}

/* ...and shown again after, with what it changed kept as real. */
static void swaps_resume(void) {
    // Each swap again, in the order pushed: what the game's routine changed is the new real value.
    for (int i = 0; i < s_swap_count; ++i) {
        s_swaps[i].real = *s_swaps[i].at;
        *s_swaps[i].at = s_swaps[i].location == -2  ? 1
                         : s_swaps[i].location >= 0 ? (uint8_t)had(s_swaps[i].location)
                                                    : 0;
    }
}

/* An NPC may save before its update returns. Never serialize the ownership
 * bytes shown only to its collection test. Nested save calls must not resume
 * the substitutions until the outermost save has finished. */
static unsigned s_save_depth;
static void (*s_save_prepare)(int32_t, int32_t);
static int32_t (*s_request_autosave)(int32_t, int32_t);
static void save_scope_enter(void) {
    if (s_save_depth++ == 0) { menu_suspend(); swaps_suspend(); }
}
static void save_scope_leave(void) {
    if (--s_save_depth == 0) { swaps_resume(); menu_resume(); }
}
static void save_prepare(int32_t buffer, int32_t slot) {
    save_scope_enter();
    s_save_prepare(buffer, slot);
    save_scope_leave();
}
static int32_t request_autosave(int32_t slot, int32_t flags) {
    save_scope_enter();
    const int32_t result = s_request_autosave(slot, flags);
    save_scope_leave();
    return result;
}

static void (*s_inventory_serialize)(openrac_gaddr);
static void serialize_real_inventory(openrac_gaddr buffer) {
    if (s_gold_case >= 0 && *gold_owned(k_rando_gold_bases[s_gold_case])) {
        save_checks(saved_checks() | (1u << s_gold_case));
    }
    save_scope_enter();
    uint8_t* upgrade = s_gold_case >= 0 ? gold_owned(k_rando_gold_bases[s_gold_case]) : NULL;
    const uint8_t shown = upgrade ? *upgrade : 0;
    if (upgrade) *upgrade = s_gold_real_upgrade;
    s_inventory_serialize(buffer);
    if (upgrade) *upgrade = shown;
    save_scope_leave();
}

/* ---- giving rewards ---- */

/* Writes a line to the port's log for this mod. */
static void log_line(int level, const char* text) {
    s_api->log(s_mod, level, text);
}

/* ---- new games only ---- */

/* What the gate found of the game in progress (the log's words, gate_tell). */
enum {
    GATE_OURS,
    GATE_NEW,
    GATE_UNTAGGED,
    GATE_OTHER,
    GATE_TAKEN
};

/* The game's seed tag word (chunk 24 of the save). */
static uint32_t save_tag(void) {
    uint32_t v;
    memcpy(&v, byte_at(s_disc->save_tag), I32_BYTES);
    return v;
}

static void set_save_tag(uint32_t v) {
    memcpy(byte_at(s_disc->save_tag), &v, I32_BYTES);
}

/* Whether tag is this game's: its own seed's, or the seed it plays now (a party's host's). */
static int tag_ours(uint32_t tag) {
    return tag != 0 && (tag == s_own_tag || tag == rando_seed_tag(s_code));
}

/* Whether the mod changes the game in progress: it has this seed's tag, or the setting lets it
 * take over any game. */
static int rando_on(void) {
    return !s_new_game_only || tag_ours(save_tag());
}

/* The Items-menu checks and the consumed Raritanium, in the save record of the gold-case and
 * NPC checks (reward_state.inc). Only a game of this seed keeps them. */
#define MENU_CHECK_SHIFT 23
#define MENU_CONSUMED_BIT (1u << 29)
static void menu_store(void) {
    if (!s_menu_save || !rando_on()) {
        return;
    }
    const uint32_t others = saved_checks() & ~((0x3Fu << MENU_CHECK_SHIFT) | MENU_CONSUMED_BIT);
    save_checks(
        others | (s_menu_checks << MENU_CHECK_SHIFT) | (s_menu_consumed ? MENU_CONSUMED_BIT : 0)
    );
}

static void menu_restore(void* user) {
    (void)user;
    const uint32_t checks = s_menu_save ? saved_checks() : 0;
    s_menu_checks = (checks >> MENU_CHECK_SHIFT) & 0x3Fu;
    s_menu_consumed = (checks & MENU_CONSUMED_BIT) ? 1u : 0u;
}

/* One line in the log each time the game in progress turns out another. */
static void gate_tell(int what, uint32_t tag) {
    if (what == s_told && tag == s_told_tag) {
        return;
    }
    s_told = what;
    s_told_tag = tag;

    char line[256];
    switch (what) {
        case GATE_NEW:
            snprintf(
                line, sizeof line, "a new game, randomized with seed %s from the start", s_code
            );
            break;
        case GATE_UNTAGGED:
            snprintf(
                line,
                sizeof line,
                "this game was not started with the item randomizer (its "
                "save has no seed tag), so it plays as the game does; start a new game to play "
                "seed %s",
                s_code
            );
            break;
        case GATE_OTHER:
            snprintf(
                line,
                sizeof line,
                "this game was started with another seed (tag %08X), not "
                "%s, so it plays as the game does; put that seed's code in the settings to go "
                "on with it",
                (unsigned)tag,
                s_code
            );
            break;
        case GATE_TAKEN:
            snprintf(
                line,
                sizeof line,
                "\"New games only\" is off: this game, started without "
                "seed %s, is randomized from here on",
                s_code
            );
            break;
        default:
            snprintf(line, sizeof line, "a game of seed %s, randomized", s_code);
            break;
    }
    log_line(
        what == GATE_UNTAGGED || what == GATE_OTHER ? OPENRAC_LOG_WARN : OPENRAC_LOG_INFO, line
    );
}

/* At each tick in a level: with the setting off a game with no tag gets this seed's; then the log
 * says what the game in progress is. */
static void gate_tick(void) {
    const uint32_t tag = save_tag();

    if (tag_ours(tag)) {
        if (s_told_tag != tag) {
            gate_tell(GATE_OURS, tag);
        }
    } else if (!s_new_game_only) {
        // Taken over: a game with no tag gets this seed's (another seed's is left as it is).
        if (tag == 0) {
            save_checks(0);
            set_save_tag(rando_seed_tag(s_code));
            gate_tell(GATE_TAKEN, rando_seed_tag(s_code));
        }
    } else {
        gate_tell(tag == 0 ? GATE_UNTAGGED : GATE_OTHER, tag);
    }
}

/* Hook for New Game: the disc's starting save, then this seed's tag, so the game's first save
 * carries it. Not inside challenge mode's start, which keeps the tag the game had. */
static void new_game(void) {
    s_new_game();

    if (!s_in_new_game_plus) {
        save_checks(0);
        set_save_tag(rando_seed_tag(s_code));
        gate_tell(GATE_NEW, rando_seed_tag(s_code));
    }
}

/* Hook for challenge mode's start: the game reset to level 0 with its progress, its tag (or none)
 * among it. */
static void new_game_plus(int32_t slot) {
    const uint32_t tag = save_tag(), checks = saved_checks();
    s_in_new_game_plus = 1;
    s_new_game_plus(slot);
    s_in_new_game_plus = 0;
    set_save_tag(tag);
    if (tag_ours(tag)) {
        save_checks(checks);
    }
}

/* The text of a message of this level's table, in game memory; null without the function. */
static const char* message(int id) {
    return s_msg_string != NULL && id != 0 ? (const char*)OPENRAC_G(s_api, s_msg_string(id)) : NULL;
}

/* Adds a word to the banner's text at `at`, highlighted or plain; the new end. */
static size_t add_word(char* text, size_t at, const char* word, int highlight) {
    const size_t room = BANNER_TEXT_SIZE - 1 - at;

    // Marks and the word, all of it or none: the game's box takes a line.
    if (word != NULL && strlen(word) + 3 <= room) {
        // The highlight's marks go around the word.
        if (highlight) {
            text[at++] = TEXT_HIGHLIGHT;
        }

        memcpy(text + at, word, strlen(word));
        at += strlen(word);

        // ...and the mark back.
        if (highlight) {
            text[at++] = TEXT_NORMAL;
        }
    }

    text[at] = 0;
    return at;
}

/* The banner of a reward: its name, in the player's language; "Infobot" and the name for a planet. */
static void notice_text(rando_reward r, char* text) {
    size_t at = 0;
    text[0] = 0;

    if (r.kind == REWARD_SPECIAL) {
        add_word(text,at,rando_special_name(r.value),1);
        return;
    }
    // A bolt pack: its bolts. A gold bolt pack: how many, then the game's word.
    if (r.kind == REWARD_BOLTS) {
        char bolts[32];
        snprintf(bolts, sizeof bolts, "%d Bolts", s_bolt_pack);
        add_word(text, at, bolts, 1);
        return;
    }
    if (r.kind == REWARD_GOLD_BOLT && rando_gold_count(r) > 1) {
        char count[16];
        snprintf(count, sizeof count, "%d ", rando_gold_count(r));
        at = add_word(text, at, count, 0);
    }
    // A planet is an infobot's coordinates: the word before the name says so.
    if (r.kind == REWARD_PLANET) {
        at = add_word(text, at, message(RANDO_TEXT_INFOBOT), 1);
        at = add_word(text, at, " ", 0);
    }

    add_word(text, at, message(rando_reward_text(r)), 1);
}

/* Puts this notice's text in the game's banner. */
static void show_notice(void) {
    memcpy(level_byte_at(s_disc->banner_text), s_notice_text, strlen(s_notice_text) + 1);
    set32(level_byte_at(s_disc->banner_ticks), NOTICE_TICKS);
}

/* A pickup's own script (the Trespasser's and Blarg's Hydrodisplacer's, the Pilot's Helmet's) shows a
 * banner of its own after GiveItem: the place's vanilla item. A reward given inside such a script
 * (s_pickup_script) is not queued: the first banner the game shows after it, within
 * PICKUP_BANNER_WINDOW ticks in control, is written over with the reward's, and again for
 * NOTICE_HOLD ticks. No banner by then: the reward is queued as any other. */
#define PICKUP_BANNER_WINDOW 300
static int s_pickup_script;
static rando_reward s_pickup_reward;
static int s_pickup_armed;
static int s_pickup_window;
static int32_t s_pickup_banner_last;
static uint32_t s_pickup_load;

static void queue_notice(rando_reward r);

static void pickup_banner_tick(int phase, uint32_t load) {
    const int32_t ticks = get32(level_byte_at(s_disc->banner_ticks));
    // A new level load: the reward's banner waits its turn as any other.
    if (load != s_pickup_load) {
        s_pickup_load = load;
        if (s_pickup_armed) {
            s_pickup_armed = 0;
            queue_notice(s_pickup_reward);
        }
    }
    if (s_pickup_armed) {
        if (ticks > s_pickup_banner_last) {
            notice_text(s_pickup_reward, s_notice_text);
            s_pickup_armed = 0;
            if (s_notice_text[0] != 0) {
                memcpy(level_byte_at(s_disc->banner_text), s_notice_text, strlen(s_notice_text) + 1);
                s_notice_hold = NOTICE_HOLD;
            }
        } else if (phase == OPENRAC_PLAY_PLAYING && --s_pickup_window <= 0) {
            s_pickup_armed = 0;
            queue_notice(s_pickup_reward);
        }
    }
    s_pickup_banner_last = get32(level_byte_at(s_disc->banner_ticks));
}

/* A reward's banner is due. Oldest are shown first; one past the queue is dropped (the log has it). */
static void queue_notice(rando_reward r) {
    if (s_pickup_script > 0) {
        // A second reward in the same script: the first waits its turn as any other.
        if (s_pickup_armed && s_notice_count < NOTICE_QUEUE) {
            s_notices[s_notice_count++] = s_pickup_reward;
        }
        s_pickup_reward = r;
        s_pickup_armed = 1;
        s_pickup_window = PICKUP_BANNER_WINDOW;
        return;
    }
    // The queue holds what a scene's worth of rewards can be.
    if (s_notice_count < NOTICE_QUEUE) {
        s_notices[s_notice_count++] = r;
    }
}

/* Each tick: the banner that shows goes on being written over the game's for NOTICE_HOLD ticks; the
 * next waits for the player to be in control, and for the banner before it to have been read. */
static void run_notices(void) {
    // The one showing goes first, so that what the game's update showed this tick is overwritten.
    if (s_notice_hold > 0) {
        --s_notice_hold;
        show_notice();
        return;
    }

    openrac_play_status status;
    memset(&status, 0, sizeof status);
    status.size = sizeof status;

    // Nothing waits, or a scene, a menu or a load is on: the banner would be lost.
    if (s_notice_count == 0 || s_api->play_status(&status) != OPENRAC_HOOK_OK
        || status.phase != OPENRAC_PLAY_PLAYING
        || get32(level_byte_at(s_disc->banner_ticks)) > NOTICE_TICKS / 2) {
        return;
    }

    notice_text(s_notices[0], s_notice_text);
    memmove(s_notices, s_notices + 1, (size_t)--s_notice_count * sizeof s_notices[0]);

    // No text (a disc's build without the function): the log has said it.
    if (s_notice_text[0] != 0) {
        s_notice_hold = NOTICE_HOLD;
        show_notice();
    }
}

/* The equip GiveItem takes for a reward at a place that gives with `equip`: the place's, but while
 * Clank plays (he holds no item), and never the Hydro-Pack: it sits in the back slot, where the
 * hero's jumps test for another pack, and comes on by itself in the water, as Edwina's give has it. */
static int32_t reward_equip(int item, int32_t equip) {
    return item != ITEM_HYDRO_PACK && !clank_playing() ? equip : 0;
}

/* The banner as it is, to put back after a routine of the game's that shows one: GiveItem's and
 * UnlockPlanet's are in the text of the level the reward comes from, and read "Paradox: This message
 * does not exist" in any other. */
typedef struct kept_banner {
    char text[BANNER_TEXT_SIZE];
    int32_t ticks;
} kept_banner;

static void banner_keep(kept_banner* k) {
    memcpy(k->text, level_byte_at(s_disc->banner_text), sizeof k->text);
    k->ticks = get32(level_byte_at(s_disc->banner_ticks));
}

static void banner_put_back(const kept_banner* k) {
    memcpy(level_byte_at(s_disc->banner_text), k->text, sizeof k->text);
    set32(level_byte_at(s_disc->banner_ticks), k->ticks);
}

/* Gives item through the game's GiveItem, as itself: its obtained byte (its own location's), the
 * vendor's stock and the banner left as they were. */
static void give_as_itself(int item, int32_t equip) {
    const uint8_t before = *obtained(item);
    // GiveItem marks a vendor weapon bought in the stock (or adds it): for a weapon that is a
    // slot, the stock is the slots', so it stays as it was (the list sells its ammo).
    uint8_t* stock = byte_at(s_disc->vendor_stock);
    uint8_t kept[VENDOR_STOCK_SIZE];
    const int slot = vendor_slot(item) >= 0;
    kept_banner banner;
    banner_keep(&banner);

    // A vendor slot's weapon: remember the stock to put it back after GiveItem.
    if (slot) {
        memcpy(kept, stock, sizeof kept);
    }

    s_item_give(item, equip);

    // Put the slots' stock back, as said above.
    if (slot) {
        memcpy(stock, kept, sizeof kept);
    }

    banner_put_back(&banner);

    // The game sets this for a Drone Device bought, however it is had here.
    if (item == ITEM_DRONE_DEVICE) {
        *byte_at(s_disc->drone_flag) = 1;
    }

    *obtained(item) = before;
}

/* The player has the reward in his hands now. equip: as GiveItem's. */
static void put_reward(rando_reward r, int32_t equip) {
    r = progressive_next(r);

    // The reward is an item, a planet or a gold bolt, each given its own way.
    if (r.kind == REWARD_GOLD_WEAPON
        && s_plan.settings.progressive_weapons == RANDO_PROGRESSIVE_WEAPONS_VANILLA) {
        // The upgrade alone: it shows once its weapon is had.
        *gold_owned(r.value) = 1;
    } else if (r.kind == REWARD_GOLD_WEAPON) {
        give_as_itself(r.value, reward_equip(r.value, equip));
        *gold_owned(r.value) = 1;
    } else if (r.kind == REWARD_BOLTS) {
        add_bolts(s_bolt_pack);
    } else if (r.kind == REWARD_SPECIAL) {
        menu_give_special(r.value);
    } else if (r.kind == REWARD_ITEM) {
        give_as_itself(r.value, reward_equip(r.value, equip));
    } else if (r.kind == REWARD_PLANET) {
        kept_banner banner;
        banner_keep(&banner);
        unlock_planet_once(r.value);
        banner_put_back(&banner);
    }
}

/* Adds a find to received.txt in the data folder, and its end to the store of the mod's page in the
 * launcher (ui/), which shows the newest first. A folder that cannot be written loses the line,
 * nothing more. */
static void note_received(const char* where, const char* what) {
    rando_note_received(RANDO_RECEIVED_FILE, RANDO_RECEIVED_STORE, s_code, where, what);
}

/* Gives location's reward, with its banner to come. mark: an item whose obtained byte is then set
 * (the location's own, when it is GiveItem's), or -1. */
static void give_reward(int location, int32_t equip, int mark) {
    // A progressive reward gives the next of its set, and its banner names that.
    const rando_reward r = progressive_next(s_plan.reward[location]);
    char line[160];
    char what[64];
    swaps_suspend();

    // The location is its own item's: the byte is its own.
    if (r.kind == REWARD_ITEM && rando_locations[location].key == r.value
        && rando_locations[location].kind < LOC_INFOBOT) {
        put_reward(r, equip);
        *obtained(r.value) = 1;
    } else {
        put_reward(r, equip);
    }

    // The location's own item is marked had, which its pickups and NPCs test and the save keeps.
    if (mark >= 0) {
        *obtained(mark) = 1;
    }

    swaps_resume();
    queue_notice(r);
    rando_reward_name(r, what, sizeof what);
    snprintf(line, sizeof line, "%s gave %s", rando_locations[location].name, what);
    log_line(OPENRAC_LOG_INFO, line);
    note_received(rando_locations[location].name, what);
}

static int menu_mode(void) {
    return rando_on() && !s_plan.settings.legacy_items && (s_plan.settings.pools & POOL_ITEMS) ? 1 : 0;
}
static void menu_collected(int index) {
    const int row=menu_location_row(index);
    if (row>=0) {
        give_reward(row,0,-1);
        s_seen[row]=1;
    }
}

/* Each level's start: every location had has given its reward. One that has not lost it to a save
 * made before the reward came (a gold bolt's autosave comes before this game's tick check). No
 * banner: this is not a find. */
static void give_lost_rewards(void) {
    // Every location this seed shuffles that the game has had.
    for (size_t i = 0; i < rando_location_count; ++i) {
        // Had, and the player does not hold what it gives (a gold bolt counts by the place itself).
        if (s_plan.shuffled[i] && s_plan.reward[i].kind != REWARD_GOLD_BOLT
            && s_plan.reward[i].kind != REWARD_BOLTS && had((int)i) && !held(s_plan.reward[i])) {
            char line[160];
            char what[64];
            const rando_reward r = progressive_next(s_plan.reward[i]);
            put_reward(r, 0);
            rando_reward_name(r, what, sizeof what);
            snprintf(line, sizeof line, "%s had given %s: back", rando_locations[i].name, what);
            log_line(OPENRAC_LOG_INFO, line);
        }
    }
}

/* What a party passed on came from somewhere: that place of this game is spent. */
static void spend_location_of(rando_reward r) {
    int spent = 0;

    // The one shuffled location that holds this reward, when it is still to be had here.
    for (size_t i = 0; i < rando_location_count; ++i) {
        // Rewards are unique in a placement: at most one row holds this one.
        if (s_plan.shuffled[i] && s_plan.reward[i].kind == r.kind
            && s_plan.reward[i].value == r.value && !had((int)i)) {
            set_had((int)i);
            s_seen[i] = 1;
            spent = 1;
        }
    }

    // None: the item came from a progressive reward of its set, of which one place is spent.
    const int set = spent ? -1 : rando_progressive_set(r);
    for (size_t i = 0; set >= 0 && i < rando_location_count; ++i) {
        if (s_plan.shuffled[i] && s_plan.reward[i].kind == REWARD_PROGRESSIVE
            && s_plan.reward[i].value == set && !had((int)i)) {
            set_had((int)i);
            s_seen[i] = 1;
            break;
        }
    }
}

/* ---- the hooks ---- */

/* The vendor's menu entry the buy dialog is buying slot `item` from: the entry under the cursor,
 * while the dialog makes its purchase; null for any other GiveItem. */
static uint8_t* vendor_purchase(int item) {
    // Only a vendor slot's item can be a purchase.
    if (vendor_slot(item) < 0) {
        return NULL;
    }

    uint8_t* menu = level_byte_at(s_disc->vendor_menu);
    const int32_t cursor = get32(menu + VENDOR_CURSOR);

    // Only the buy dialog's purchase step, with the cursor on a real entry, is a purchase.
    if (get32(menu + VENDOR_DIALOG) != VENDOR_DIALOG_BUY || cursor < 0
        || cursor >= VENDOR_MAX_ENTRIES) {
        return NULL;
    }

    uint8_t* entry = menu + VENDOR_ENTRIES + (uint32_t)cursor * VENDOR_ENTRY_SIZE;
    return get32(entry) == item && get32(entry + VENDOR_ENTRY_AMMO) == 0 ? entry : NULL;
}

/* Hook for GiveItem(id, equip): id's location's reward, and the location had. */
static void item_give(int32_t id, int32_t equip) {
    // A game not this seed's: the game's own.
    if (!rando_on()) {
        s_item_give(id, equip);
        return;
    }

    // Another player's item passed on: it, as it is, and no place of this game is had by it.
    if (s_api->api_minor >= 14 && s_api->party_replaying() && id >= 0 && id < RANDO_ITEM_COUNT) {
        const rando_reward r = {REWARD_ITEM, (uint8_t)id};
        give_as_itself(id, equip);
        spend_location_of(r);
        return;
    }

    const int location = id >= 0 && id < RANDO_ITEM_COUNT ? s_by_item[id] : -1;

    // An item with no shuffled location, or any give outside a level, is the game's own.
    if (location < 0 || !playing_level()) {
        s_item_give(id, equip);
        return;
    }

    uint8_t* entry = vendor_purchase(id);
    if (!entry) {
        acquisition_item(location);
    }
    give_reward(location, equip, id);
    s_seen[location] = 1;

    // A vendor purchase also sets the weapon the buy dialog takes as bought.
    if (entry != NULL) {
        // Right after GiveItem the dialog takes the entry's item as the one bought, whose demo
        // plays as the menu closes and which the hero is then handed: the reward when it is one of
        // the vendor's weapons (each level has their demos), else the one bought before, as it
        // was (GiveItem has equipped the reward already).
        const rando_reward r = s_plan.reward[location];
        const int demo = r.kind == REWARD_ITEM && sold_by_vendor(r.value);
        if (acquisition_vendor(location)) {
            set32(level_byte_at(s_disc->vendor_menu) + VENDOR_LAST_BOUGHT, -1);
            set32(entry, -1);
        } else {
            set32(
                entry,
                demo ? r.value : get32(level_byte_at(s_disc->vendor_menu) + VENDOR_LAST_BOUGHT)
            );
        }
        s_bought = id;
    }
}

/* Hook for UnlockPlanet(planet): the infobot's reward while its update runs, else the game's. */
static void planet_unlock(int32_t planet) {
    // A game not this seed's: the game's own.
    if (!rando_on()) {
        unlock_planet_once(planet);
        return;
    }

    if (s_npc_running >= 0 && k_rando_npcs[s_npc_running].planet == planet) {
        int row = rando_npc_row(s_npc_running);
        if (row >= 0 && s_plan.shuffled[row]) {
            if (!had(row)) {
                set_had(row);
                give_reward(row, 0, -1);
                s_seen[row] = 1;
            }
            return;
        }
    }

    // Another player's coordinates passed on: they, as they are, and their place is spent here.
    if (s_api->api_minor >= 14 && s_api->party_replaying()) {
        const rando_reward r = {REWARD_PLANET, (uint8_t)planet};
        kept_banner banner;
        banner_keep(&banner);
        unlock_planet_once(planet);
        banner_put_back(&banner);
        spend_location_of(r);
        return;
    }

    // An infobot's update is running and this is its planet: give its location's reward.
    if (s_infobot >= 0 && rando_locations[s_infobot].vanilla.value == planet) {
        const int location = s_infobot;
        if (!had(location)) {
            set_had(location);
            give_reward(location, 0, -1);
        }
        s_seen[location] = 1; /* the game marks its trigger slot next */
        return;
    }

    unlock_planet_once(planet); /* an NPC's coordinates, or the planet arrived at */
}

/* Hook for an infobot's update: runs it with its planet's flag showing its location's had state,
 * and its banner showing the planet it now gives. */
static void infobot_update(openrac_gaddr moby) {
    // A game not this seed's: the game's own.
    if (!rando_on()) {
        s_infobot_update(moby);
        return;
    }

    const int level = current_level();
    const int mission = OPENRAC_GREF(s_api, uint8_t, moby + MOBY_MISSION);
    const int location = level >= 0 && level < LEVEL_COUNT && mission < TRIGGER_SLOTS
                             ? s_by_infobot[level][mission]
                             : -1;
    const openrac_gaddr pvars = OPENRAC_GREF(s_api, openrac_gaddr, moby + MOBY_PVARS);
    const int planet = location >= 0 && pvars != 0 ? i32_at(pvars + INFOBOT_PLANET) : -1;

    // Blarg's shuttle spawns an infobot of Rilgar's coordinates, its mission not the location's: the
    // shuttle (an NPC) gave its reward. Touched, it shows the reward's sequence.
    if (location < 0 && level == LEVEL_BLARG && pvars != 0
        && i32_at(pvars + INFOBOT_PLANET) == LEVEL_RILGAR) {
        for (int i = 0; i < RANDO_NPC_COUNT; ++i) {
            if (k_rando_npcs[i].level == LEVEL_BLARG && k_rando_npcs[i].planet == LEVEL_RILGAR) {
                const int row = rando_npc_row(i);
                if (row >= 0 && s_plan.shuffled[row] && had(row)
                    && acquisition_npc_infobot(moby, row)) {
                    return;
                }
                break;
            }
        }
    }

    // Not a shuffled infobot, or its planet is not the one the table has: the game's own.
    if (location < 0 || planet != rando_locations[location].vanilla.value) {
        s_infobot_update(moby);
        return;
    }

    if (acquisition_infobot(moby, location)) {
        return;
    }
    swap_push(planet_flag(planet), location);
    s_infobot = location;
    // Its last state shows its planet's banner: the planet it gave, when it gave one.
    const rando_reward r = s_plan.reward[location];
    const int banner = OPENRAC_GREF(s_api, uint8_t, moby + MOBY_STATE) == INFOBOT_STATE_BANNER;

    // Show the banner of the planet the reward is, in place of the infobot's own.
    if (banner && r.kind == REWARD_PLANET) {
        put_i32(pvars + INFOBOT_PLANET, r.value);
    }

    s_infobot_update(moby);

    // The infobot's own planet back in its pvars.
    if (banner && r.kind == REWARD_PLANET) {
        put_i32(pvars + INFOBOT_PLANET, planet);
    }

    s_infobot = -1;
    swap_pop();
}

/* An update that tests owned[item] for "already given": run with that byte showing the
 * location's had state. */
static void run_shown(void (*update)(openrac_gaddr), openrac_gaddr moby, int item) {
    const int location = s_by_item[item];

    // The item's place is not shuffled, or the game is not this seed's: the game's own update.
    if (location < 0 || !rando_on()) {
        update(moby);
        return;
    }

    swap_push(owned(item), location);
    update(moby);
    swap_pop();
}

/* Hook for the Pilot's Helmet's pickup: it tests "owned", and after it gives it hands the hero the
 * helmet to wear (g_hero_pending_item_2): with something else given, the head stays as it was. */
static void helmet_shown(uint32_t moby) {
    ++s_pickup_script;
    run_shown(s_helmet_update, moby, ITEM_PILOTS_HELMET);
    --s_pickup_script;
}

static void helmet_update(openrac_gaddr moby) {
    // A game not this seed's: the game's own.
    if (!rando_on()) {
        s_helmet_update(moby);
        return;
    }

    uint8_t* pending = byte_at(s_disc->hero_pending);
    const int32_t before = get32(pending);
    acquisition_run(moby, helmet_shown);

    // The hero was handed what he does not own.
    if (get32(pending) == ITEM_PILOTS_HELMET && !*owned(ITEM_PILOTS_HELMET)) {
        set32(pending, before);
    }
}

/* Hooks for the other updates that test "owned": Helga, the robot Qwark who starts her course, Big
 * Al, Bob, Edwina and the O2 Mask's second pickup. */
static void robot_qwark_update(openrac_gaddr moby) {
    run_shown(s_robot_qwark_update, moby, ITEM_SWINGSHOT);
}

static void o2_pickup_update(openrac_gaddr moby) {
    run_shown(s_o2_pickup_update, moby, ITEM_O2_MASK);
}

/* Kerwan links are valid only for the game load that supplied them. */
static int kerwan_randomizer_active(void) { return rando_on(); }
#include "kerwan_access.inc"
#include "pack_purchase_dialog.inc"

static void big_al_prompt_update(openrac_gaddr moby) {
    const int row = s_by_item[ITEM_HELI_PACK];
    if (current_level() == LEVEL_KERWAN && rando_on() && row >= 0) {
        sync_pack_purchase_dialog(moby, ITEM_HELI_PACK, had(row));
    }
    big_al_update(moby);
}
static int return_ship_active(void) { return rando_on(); }
#include "return_ship.inc"
#include "blarg_return.inc"
#include "thruster_worn.inc"
#include "novalis_ship.inc"

static int aridia_reward_collected(void) {
    const int loc = s_by_item[ITEM_TRESPASSER];
    return rando_on() && loc >= 0 && had(loc);
}
#include "aridia_access.inc"

static int blarg_o2_access_active(void) { return rando_on(); }
static openrac_gaddr blarg_moby_pool(void) {
    return (openrac_gaddr)get32(level_byte_at(s_disc->moby_base));
}
#include "blarg_access.inc"
#include "pickup_platforms.inc"
#include "orxon_access.inc"
static int kalebo_taxi_mode(void) { return rando_on(); }
#include "kalebo_taxi.inc"


static void bob_update(openrac_gaddr moby) {
    const int row = s_by_item[ITEM_THRUSTER_PACK];
    if (current_level() == LEVEL_POKITARU && rando_on() && row >= 0) {
        sync_pack_purchase_dialog(moby, ITEM_THRUSTER_PACK, had(row));
    }
    run_shown(s_bob_update, moby, ITEM_THRUSTER_PACK);
}

static void edwina_update(openrac_gaddr moby) {
    const int row = s_by_item[ITEM_HYDRO_PACK];
    if (current_level() == LEVEL_HOVEN && rando_on() && row >= 0) {
        sync_pack_purchase_dialog(moby, ITEM_HYDRO_PACK, had(row));
    }
    run_shown(s_edwina_update, moby, ITEM_HYDRO_PACK);
}

/* Whether Orxon's landing should play Clank's part however the O2 Mask stands: it holds two
 * locations and starts only without the mask, which a seed can give before Orxon. */
static int orxon_clank_part_due(void) {
    return rando_on() && *owned(ITEM_O2_MASK)
           && *trigger(LEVEL_ORXON, ORXON_CLANK_MISSION) != TRIGGER_DONE
           && current_level() == LEVEL_ORXON;
}

/* Hook for the ship's landing and take-off: the chunks it loads on Orxon go by the O2 Mask. */
static void ship_transition(int32_t mode) {
    const int shown = orxon_clank_part_due();

    // Orxon's chunks for Clank's start.
    if (shown) {
        swap_push(owned(ITEM_O2_MASK), -1);
    }

    s_ship_transition(mode);

    // The real byte back.
    if (shown) {
        swap_pop();
    }
}

/* The Orxon mission Ratchet's infobot marks done ("Orxon: Ratchet's infobot"), and the gold bolt
 * behind the Visibomb Gun ("Orxon: gold bolt 1"). */
#define ORXON_RATCHET_MISSION 4
#define ORXON_VISIBOMB_GOLD_BOLT 0

/* Whether Ratchet may ride Clank's elevator: class 22 (update_hero_relocation_trigger) sends whoever
 * lacks the O2 Mask up it, and turns it off for one who has the mask. Once Ratchet's infobot or the
 * Visibomb's gold bolt is had, Ratchet rides it too (as the Archipelago mod lets him). */
static int orxon_ratchet_ride(void) {
    if (!rando_on() || current_level() != LEVEL_ORXON || !*owned(ITEM_O2_MASK)
        || *byte_at(s_disc->hero_clank) != 0) {
        return 0;
    }
    return *trigger(LEVEL_ORXON, ORXON_RATCHET_MISSION) == TRIGGER_DONE
           || *gold_bolt(LEVEL_ORXON, ORXON_VISIBOMB_GOLD_BOLT) != 0;
}

/* Hook for class 22 on Orxon, which starts Clank there when there is no O2 Mask, and lets Ratchet
 * ride Clank's elevator once orxon_ratchet_ride says. */
static void orxon_start_update(openrac_gaddr moby) {
    const int shown = orxon_clank_part_due() || orxon_ratchet_ride();

    // Clank's start.
    if (shown) {
        swap_push(owned(ITEM_O2_MASK), -1);
    }

    s_orxon_start_update(moby);

    // The real byte back.
    if (shown) {
        swap_pop();
    }
}

/* Hook for Help_Request: a tutorial of the item the game thinks it gave is left out when it gave
 * another. 1: as queued, so that the game asks no more. */
static int32_t help_request(int32_t message_id, int32_t slot) {
    // The messages that teach an item (none left out in a game not this seed's).
    for (size_t i = 0; rando_on() && i < rando_item_help_count; ++i) {
        const rando_item_help* h = &rando_item_helps[i];

        // This one's item has a shuffled place whose reward is another.
        if (h->message == message_id && s_by_item[h->item] >= 0) {
            const rando_reward r = s_plan.reward[s_by_item[h->item]];

            // Another reward came: nothing to teach.
            if (r.kind != REWARD_ITEM || r.value != h->item) {
                return 1;
            }
        }
    }

    return s_help_request(message_id, slot);
}

/* The level's start: the check each tick takes what is had now as seen (a save loaded, a new
 * game), and the starting Bomb Glove, when shuffled, is its location's. */
static void sync_seen(void) {
    // Every location's current state, so the tick check starts from what the game already has.
    for (size_t i = 0; i < rando_location_count; ++i) {
        s_seen[i] = s_plan.shuffled[i] ? (uint8_t)had((int)i) : 0;
    }
}

/* Ownership does not gate Circle or Triangle: hero_switch_item reads last_weapon_id directly,
 * and the double-tap path also reads quick_swap_item. initialize_hero defaults a zero last
 * weapon to Bomb Glove, so use the wrench rather than zero until a real weapon is selected.
 * The hero's pending/selected/saved slot-0 items are +0x20B8/+0x20D4/+0x20F0 in struct Hero;
 * its current item is +0x10B8. Queue a normal switch instead of editing a live item's moby. */
static void guard_unowned_bomb_glove(void) {
    if (!rando_on() || !playing_level() || *owned(ITEM_BOMB_GLOVE)) {
        return;
    }

    uint8_t* last = byte_at(s_disc->last_weapon);
    uint8_t* quick_swap = byte_at(s_disc->quick_swap);
    uint8_t* hero = byte_at(s_disc->hero);
    uint8_t* pending = hero + 0x20B8u;
    uint8_t* saved = hero + 0x20F0u;

    if (get32(last) == ITEM_BOMB_GLOVE) {
        set32(last, ITEM_WRENCH);
    }
    if (get32(quick_swap) == ITEM_BOMB_GLOVE) {
        set32(quick_swap, ITEM_WRENCH);
    }
    if (get32(saved) == ITEM_BOMB_GLOVE) {
        set32(saved, ITEM_WRENCH);
    }

    const int32_t next = get32(pending);
    if (next == ITEM_BOMB_GLOVE
        || (next == 0
            && (get32(hero + 0x10B8u) == ITEM_BOMB_GLOVE
                || get32(hero + 0x20D4u) == ITEM_BOMB_GLOVE))) {
        set32(pending, ITEM_WRENCH);
    }
}

#include "planet_vendor_stock.inc"

/* After the game gave the Bomb Glove at a level start and the reward was another, undoes what
 * the game did for the glove: its place first in the stock, and as the weapon a double tap goes
 * back to. before: the stock as it was; last_before: that weapon as it was. */
static void take_back_bomb_glove(
    uint8_t* stock, const uint8_t before[VENDOR_STOCK_SIZE], uint8_t* last, int32_t last_before
) {
    // The glove is not owned (the reward was another), the game put it first in the stock, and
    // that is a change: take it out again.
    if (!*owned(ITEM_BOMB_GLOVE) && stock[0] == (ITEM_BOMB_GLOVE | STOCK_AMMO)
        && before[0] != stock[0]) {
        memmove(stock, stock + 1, VENDOR_STOCK_SIZE - 1);
        stock[VENDOR_STOCK_SIZE - 1] = STOCK_END;

        // The game's first entry was pushed out of a full stock or dropped: bring it back first,
        // unless the stock lists that item already.
        if (before[0] != STOCK_END && stock[VENDOR_STOCK_SIZE - 1] == STOCK_END) {
            int present = 0;

            // Whether the stock lists the item the game's first entry held, as the item or as its ammo.
            for (int i = 0; i < VENDOR_STOCK_SIZE && stock[i] != STOCK_END; ++i) {
                present |= (stock[i] & STOCK_ITEM) == (before[0] & STOCK_ITEM);
            }

            // Not listed: it goes back to the front.
            if (!present) {
                memmove(stock + 1, stock, VENDOR_STOCK_SIZE - 1);
                stock[0] = before[0];
            }
        }

        // The double tap's weapon was made the glove: put it back.
        if (get32(last) == ITEM_BOMB_GLOVE) {
            set32(last, last_before);
        }
    }
}

/* The level's stock init when the starting Bomb Glove is shuffled: the game gives the Bomb Glove
 * (the reward, through item_give), then puts it first in the stock and makes it the weapon a
 * double tap goes back to: when the reward was something else, the stock and that weapon are put
 * back as they were. start: the Bomb Glove's location. */
static void init_stock_for_start(int start) {
    uint8_t* stock = byte_at(s_disc->vendor_stock);
    uint8_t* last = byte_at(s_disc->last_weapon);
    uint8_t before[VENDOR_STOCK_SIZE];
    memcpy(before, stock, sizeof before);
    const int32_t last_before = get32(last);
    swap_push(owned(ITEM_BOMB_GLOVE), start);
    s_init_level_stock();
    swap_pop();
    take_back_bomb_glove(stock, before, last, last_before);
}

/* Hook for VendorStockLevelInit: the game's, with the starting Bomb Glove given as its location's
 * reward when that is shuffled. */
static void init_level_stock(void) {
    sync_seen();

    // A game not this seed's: the game's own stock.
    if (!rando_on()) {
        s_init_level_stock();
        sync_seen();
        return;
    }

    const int start = s_by_item[ITEM_BOMB_GLOVE];

    // The starting Bomb Glove is a shuffled location, inside a level: give its reward.
    if (start >= 0 && rando_locations[start].kind == LOC_START && playing_level()) {
        init_stock_for_start(start);
    } else {
        s_init_level_stock();
    }

    give_lost_rewards();
    guard_unowned_bomb_glove();
    planet_vendor_stock_dedupe(byte_at(s_disc->vendor_stock));
    planet_vendor_stock_sync();
    sync_seen();
}

/* The ammo entries for the slots that were bought: in place of a bought slot, the ammo of its
 * reward when that is a weapon owned, else of its own weapon when owned. list: the stock being
 * built; bought: each entry's bought slot or -1; ammo: the items whose ammo is listed already. */
static void list_bought_ammo(
    uint8_t* list, const int* bought, int n, uint8_t ammo[RANDO_ITEM_COUNT]
) {
    // Each entry of the list that stands for a bought slot.
    for (int i = 0; i < n; ++i) {
        // Only the entries of bought slots.
        if (bought[i] < 0) {
            continue;
        }

        const rando_reward r = s_plan.reward[bought[i]];
        const int own = rando_locations[bought[i]].key;

        // The reward's ammo when the reward is owned and not listed already; else the slot's
        // own weapon's ammo in the same way.
        if (r.kind == REWARD_ITEM && r.value < RANDO_ITEM_COUNT && *owned(r.value)
            && !ammo[r.value]) {
            ammo[r.value] = 1;
            list[i] = (uint8_t)(r.value | STOCK_AMMO);
        } else if (*owned(own) && !ammo[own]) {
            ammo[own] = 1;
            list[i] = (uint8_t)(own | STOCK_AMMO);
        }
    }
}

/* The vendor's stock as the menu is built from it (the game lists each byte: the item for sale,
 * or with 0x40 its ammo; then the ammo of every other weapon owned):
 *   - a slot not bought: its weapon, for sale at its price;
 *   - a slot bought: in its place the ammo of its reward when that is a weapon owned, else of its
 *     own weapon when owned (from elsewhere), else nothing;
 *   - a weapon owned whose slot is still for sale: its ammo too, after the rest;
 *   - anything else as it is, but the ammo of an item not owned.
 * Each item's ammo is listed once. */
static void vendor_stock_shown(
    const uint8_t real[VENDOR_STOCK_SIZE], uint8_t shown[VENDOR_STOCK_SIZE]
) {
    uint8_t list[VENDOR_STOCK_SIZE];
    int bought[VENDOR_STOCK_SIZE];
    uint8_t ammo[RANDO_ITEM_COUNT] = {0}, sale[RANDO_ITEM_COUNT] = {0};
    int n = 0;

    // First pass: each entry of the real stock, up to its end.
    for (int i = 0; i < VENDOR_STOCK_SIZE && real[i] != STOCK_END; ++i) {
        const int item = real[i] & STOCK_ITEM;
        const int location = item < RANDO_ITEM_COUNT ? vendor_slot(item) : -1;
        bought[n] = -1;

        // An entry that is not a vendor slot of ours: kept, but ammo of what is not owned (or
        // listed already) is dropped.
        if (location < 0) {
            // Ammo of an item not owned, or listed already, is not shown.
            if ((real[i] & STOCK_AMMO)
                && (item >= RANDO_ITEM_COUNT || !*owned(item) || ammo[item])) {
                continue;
            }

            // Remember that this item's ammo is listed.
            if (real[i] & STOCK_AMMO) {
                ammo[item] = 1;
            }

            list[n++] = real[i];
        } else if (!had(location)) {
            // A slot not bought: its weapon for sale.
            sale[item] = 1;
            list[n++] = (uint8_t)item;
        } else {
            // A slot bought: a gap, filled below with ammo when there is any to list.
            bought[n] = location;
            list[n++] = STOCK_END;
        }
    }

    list_bought_ammo(list, bought, n, ammo);

    int m = 0;

    // Second pass: the gaps closed up.
    for (int i = 0; i < n; ++i) {
        // A gap left by a slot bought with no ammo to show.
        if (list[i] != STOCK_END) {
            shown[m++] = list[i];
        }
    }

    // Last, the ammo of owned weapons whose slot is still for sale, while there is room.
    for (int item = 0; item < RANDO_ITEM_COUNT && m < VENDOR_STOCK_SIZE; ++item) {
        // Last, the ammo of owned weapons whose slot is still for sale, while there is room.
        if (sale[item] && *owned(item) && !ammo[item]) {
            shown[m++] = (uint8_t)(item | STOCK_AMMO);
        }
    }

    memset(shown + m, STOCK_END, (size_t)(VENDOR_STOCK_SIZE - m));
}

#define MOBY_LIST_MAX 1024

/* The retail menu also adds ammo for owned weapons outside the planet's stock.
 * Use the same price-table test as the PDA guard, including starting weapons. */
static int has_vendor_ammunition(void) {
    const uint8_t* prices = level_byte_at(s_disc->item_price_table);
    for (int item = 0; item < VENDOR_ITEM_COUNT; ++item) {
        uint16_t ammo_price;
        memcpy(&ammo_price, prices + item * 0x18 + 0x08, sizeof ammo_price);
        if (*owned(item) && ammo_price != 0) {
            return 1;
        }
    }
    return 0;
}

/* Prevent opening a vendor whose randomizer-filtered stock is empty. */
static void guard_empty_vendor(void) {
    if (!rando_on() || s_disc == NULL
        || (strcmp(s_disc->version, "ntsc") != 0 && strcmp(s_disc->version, "pal") != 0)) {
        return;
    }

    uint8_t real[VENDOR_STOCK_SIZE];
    uint8_t shown[VENDOR_STOCK_SIZE];
    memcpy(real, byte_at(s_disc->vendor_stock), sizeof real);
    vendor_stock_shown(real, shown);

    const int empty = shown[0] == STOCK_END && !has_vendor_ammunition();

    const openrac_gaddr base = (openrac_gaddr)get32(level_byte_at(s_disc->moby_base));

    if (!base) {
        return;
    }

    static openrac_moby mobys[MOBY_LIST_MAX];
    int n = s_api->moby_list(mobys, MOBY_LIST_MAX);
    if (n > MOBY_LIST_MAX) {
        n = MOBY_LIST_MAX;
    }

    static uint32_t guarded_loads = UINT32_MAX;
    static openrac_gaddr guarded_base = 0;
    static uint8_t saved_flags[MOBY_LIST_MAX];
    static uint8_t guarded[MOBY_LIST_MAX];

    uint32_t loads = 0;
    openrac_play_status status = {0};
    if (s_api->play_status(&status) == OPENRAC_HOOK_OK) {
        loads = status.loads;
    }

    if (guarded_loads != loads || guarded_base != base) {
        memset(guarded, 0, sizeof guarded);
        guarded_loads = loads;
        guarded_base = base;
    }

    for (int i = 0; i < n; ++i) {
        if (mobys[i].oclass != 0xB || (mobys[i].flags & OPENRAC_MOBY_DEAD) || mobys[i].slot < 0
            || mobys[i].slot >= MOBY_LIST_MAX) {
            continue;
        }

        openrac_gaddr address = base + (openrac_gaddr)mobys[i].slot * 0x100u;

        uint8_t* moby = (uint8_t*)OPENRAC_G(s_api, address);

        int16_t oclass;
        memcpy(&oclass, moby + 0xA6, sizeof oclass);

        if (oclass != 0xB) {
            continue;
        }

        const int slot = mobys[i].slot;
        if (slot >= MOBY_LIST_MAX) {
            continue;
        }

        if (empty) {
            if (!guarded[slot]) {
                saved_flags[slot] = moby[0x52];
                guarded[slot] = 1;
            }
            moby[0x52] = 0;
        } else if (guarded[slot]) {
            moby[0x52] = saved_flags[slot];
            guarded[slot] = 0;
        }
    }
}

/* Block every empty vendor at the opening boundary, including after its last purchase. */
static void open_vendor_menu_hook(uint32_t moby) {
    if (rando_on() && s_disc != NULL) {
        uint8_t real[VENDOR_STOCK_SIZE];
        uint8_t shown[VENDOR_STOCK_SIZE];

        memcpy(real, byte_at(s_disc->vendor_stock), sizeof real);
        vendor_stock_shown(real, shown);

        int has_stock = 0;
        uint8_t* item_info = level_byte_at(s_disc->item_price_table);

        for (int i = 0; i < VENDOR_STOCK_SIZE && shown[i] != STOCK_END; ++i) {
            const int item = shown[i] & 0x3F;
            if (item >= VENDOR_ITEM_COUNT) {
                continue;
            }
            /* Physical vendors sell unchecked reward rows; the PDA sells ammunition only. */
            if (moby != 0 && !(shown[i] & STOCK_AMMO)) {
                has_stock = 1;
                break;
            }
            uint16_t ammo_supported;
            memcpy(&ammo_supported, item_info + item * 0x18 + 0x08, sizeof ammo_supported);

            if ((shown[i] & STOCK_AMMO) && ammo_supported != 0) {
                has_stock = 1;
                break;
            }
        }

        for (int item = 0; item < VENDOR_ITEM_COUNT && !has_stock; ++item) {
            uint16_t ammo_supported;
            memcpy(&ammo_supported, item_info + item * 0x18 + 0x08, sizeof ammo_supported);

            if (*owned(item) != 0 && ammo_supported != 0) {
                has_stock = 1;
            }
        }

        if (!has_stock) {
            return;
        }
    }

    s_open_vendor_menu(moby);
}

/* After a purchase: the list may hold another entry where the slot was (its reward's ammo), or
 * one fewer. The cursor stays on the list, and the menu shows the item now under it (the game
 * redraws it only when the cursor moves, or when a weapon for sale is under it). */
static void settle_menu_after_purchase(void) {
    uint8_t* menu = level_byte_at(s_disc->vendor_menu);
    const int32_t count = get32(menu + VENDOR_COUNT);
    int32_t cursor = get32(menu + VENDOR_CURSOR);

    // The list got shorter and the cursor is past its end: pull it back onto the last entry.
    if (count > 0 && cursor >= count) {
        cursor = count - 1;
        set32(menu + VENDOR_CURSOR, cursor);
    }

    // The item under the cursor is not the one just bought: have the menu redraw it.
    if (cursor >= 0 && cursor < VENDOR_MAX_ENTRIES
        && get32(menu + VENDOR_ENTRIES + (uint32_t)cursor * VENDOR_ENTRY_SIZE) != s_bought) {
        set32(level_byte_at(s_disc->vendor_redraw), 1);
    }

    s_bought = -1;
}

/* Hook for VendorBuildItemList(skip_unflagged): the game's, built from the stock as the menu
 * should see it (vendor_stock_shown), the real stock put back after. */
static void build_item_list(int32_t skip_unflagged) {
    // A game not this seed's: the game's own list.
    if (!rando_on()) {
        s_build_item_list(skip_unflagged);
        return;
    }

    uint8_t* stock = byte_at(s_disc->vendor_stock);
    uint8_t real[VENDOR_STOCK_SIZE], shown[VENDOR_STOCK_SIZE];
    memcpy(real, stock, sizeof real);
    vendor_stock_shown(real, shown);
    memcpy(stock, shown, sizeof shown);
    s_build_item_list(skip_unflagged);
    memcpy(stock, real, sizeof real);

    // Right after a purchase: the menu is settled for the list that changed under it.
    if (s_bought >= 0) {
        uint8_t* menu = level_byte_at(s_disc->vendor_menu);

        /*
         * The original purchase handler still initializes the selected
         * item after rebuilding the rows. Keep one valid row until the
         * vendor's normal closing transition has begun.
         */
        if ((strcmp(s_disc->version, "ntsc") == 0 || strcmp(s_disc->version, "pal") == 0)
            && get32(menu + VENDOR_COUNT) == 0) {
            set32(menu + VENDOR_CURSOR, 0);
            set32(menu + VENDOR_ENTRIES, s_bought);
            set32(menu + VENDOR_ENTRIES + VENDOR_ENTRY_AMMO, 0);
            set32(menu + VENDOR_COUNT, 1);

            set32(level_byte_at(s_disc->vendor_close_countdown), 1);
            set32(level_byte_at(s_disc->vendor_close_request), 1);
        }

        settle_menu_after_purchase();
    }
}

/* Keep the retail selector's assigned first drops, low-ammo priority and Bomb Glove
 * fallback. Only its candidate stock changes: The randomizer can grant a weapon before the
 * planet that normally puts it in the vendor stock. Never change the saved stock. */
static int32_t choose_drop(openrac_gaddr moby, openrac_gaddr out_item) {
    // Saves outside this seed retain the game's unmodified selection.
    if (!rando_on()) {
        return s_choose_drop(moby, out_item);
    }

    uint8_t* stock = byte_at(s_disc->vendor_stock);
    uint8_t real[VENDOR_STOCK_SIZE];
    const uint8_t* prices = level_byte_at(s_disc->item_price_table);
    int count = 0;
    memcpy(real, stock, sizeof real);
    memset(stock, STOCK_END, VENDOR_STOCK_SIZE);
    for (int item = 0; item < VENDOR_ITEM_COUNT && count < VENDOR_STOCK_SIZE - 1; ++item) {
        uint16_t ammo_supported;
        memcpy(&ammo_supported, prices + item * 0x18 + 0x08, sizeof ammo_supported);
        if (*owned(item) && ammo_supported != 0) {
            stock[count++] = (uint8_t)(item | STOCK_AMMO);
        }
    }
    const int32_t result = s_choose_drop(moby, out_item);
    memcpy(stock, real, sizeof real);
    return result;
}

/* The location whose slot the menu's cursor is on, while it sells one; -1 for none. */
static int slot_under_cursor(void) {
    uint8_t* menu = level_byte_at(s_disc->vendor_menu);
    const int32_t cursor = get32(menu + VENDOR_CURSOR);

    // The cursor on a real entry, and that entry for sale.
    if (cursor < 0 || cursor >= VENDOR_MAX_ENTRIES || cursor >= get32(menu + VENDOR_COUNT)) {
        return -1;
    }

    const uint8_t* entry = menu + VENDOR_ENTRIES + (uint32_t)cursor * VENDOR_ENTRY_SIZE;
    return get32(entry + VENDOR_ENTRY_AMMO) == 0 ? vendor_slot(get32(entry)) : -1;
}

/* Hook for the vendor's menu, each tick it is open: the line above the picture names what the slot
 * under the cursor holds; each_tick takes it away when the menu has gone. */
static void vendor_menu_update(void) {
    s_vendor_menu_update();
    const int location = s_vendor_hints && rando_on() ? slot_under_cursor() : -1;

    // A slot that gives something: say what.
    if (location >= 0) {
        char line[HINT_SIZE];
        char what[64];
        rando_reward_name(s_plan.reward[location], what, sizeof what);
        snprintf(line, sizeof line, "Buying this gives: %s", what);
        s_api->play_notice(s_mod, line);
        s_hint_showing = 2;
    }
}

/* Hook for GoldBolts_CountCollected: with gold bolts shuffled, the count of gold bolt rewards had,
 * at most MAX_GOLD_BOLTS; else the game's own count. */
static int32_t count_gold_bolts_hook(void) {
    // Gold bolts are not shuffled, or the game is not this seed's: the game's count is right.
    if (!(s_plan.settings.pools & (POOL_GOLD | POOL_GOLD_WEAPONS) || s_plan.settings.skill_points)
        || !rando_on()) {
        return s_count_gold_bolts();
    }

    int n = 0;

    // Count the gold bolt rewards that have been had (a gold bolt pack is its many).
    for (size_t i = 0; i < rando_location_count; ++i) {
        n += had((int)i) ? rando_gold_count(s_plan.reward[i]) : 0;
    }

    return n < MAX_GOLD_BOLTS ? n : MAX_GOLD_BOLTS;
}

/* The Metal Detector's buried bolts (the moby its update digs bolts out of: oclass 0x25D). */
#define BURIED_BOLTS_OCLASS 0x25D
#define MOBY_OCLASS_OFFSET 0xA6u
#define MOBY_PARENT_OFFSET 0xB8u

/* Whether a bolt came out of the Metal Detector's buried bolts: its source, the moby it was spawned
 * from, is of their class. */
static int dug_up(openrac_gaddr bolt) {
    const uint32_t parent = (uint32_t)i32_at(bolt + MOBY_PARENT_OFFSET);
    if (parent == 0) return 0;
    int16_t oclass;
    memcpy(&oclass, OPENRAC_G(s_api, parent + MOBY_OCLASS_OFFSET), sizeof oclass);
    return oclass == BURIED_BOLTS_OCLASS;
}

/* Hook for Moby_CollectBolt: the bolt's value counts the multiplier's times (the game has no
 * multiplier of its own: collect_bolt adds the bolt's value, and this adds the rest). */
static void collect_bolt_hook(openrac_gaddr bolt) {
    const int32_t before = get32(bolt_count());
    const int multiplier = rando_on() ? (dug_up(bolt) ? s_metal_multiplier : s_bolt_multiplier) : 1;
    s_collect_bolt(bolt);
    const int32_t value = get32(bolt_count()) - before;
    if (multiplier > 1 && value > 0) add_bolts((int64_t)value * (multiplier - 1));
}

#include "npc_reward_label.inc"
#include "npc_reward_text.inc"
#include "reward_presentation.inc"

#include "reward_acquisition.inc"

#include "reward_extra_hooks.inc"

#include "gold_cases.inc"

/* Each tick: a location had since the last tick without passing through a hook (a gold bolt, a
 * route that writes the bytes itself) gets its reward, unless it is the player's already (a save
 * just loaded has its rewards). A place that wrote its own item's bytes gives that item back. */
static int random_start_level(void) { return rando_on() && s_plan.settings.random_start ? s_plan.start_level : 0; }
#include "random_start.inc"

static void each_tick(void* user) {
    (void)user;
    menu_refresh();
    uint32_t reward_load = 0;
    int reward_phase = play_phase(&reward_load);
    acquisition_tick(reward_phase, reward_load);
    presentation_tick(reward_phase);
    novalis_ship_tick(reward_phase, reward_load);
    return_ship_tick(reward_phase, reward_load);
    blarg_return_tick(reward_phase, reward_load);

    // Confirmations expire after three seconds; interaction hints refresh a short lease.
    if (s_hint_showing > 0 && --s_hint_showing == 0) {
        s_api->play_notice(s_mod, NULL);
    }

    // Outside the story's levels the mod leaves the game alone.
    if (!playing_level()) {
        orxon_access_tick(reward_phase, reward_load, 0);
        return;
    }

    gate_tick();
    random_start_tick(reward_phase, reward_load);
    orxon_access_tick(reward_phase, reward_load, rando_on());

    // A game not this seed's: nothing is the mod's; what it has is not news when one becomes so.
    if (!rando_on()) {
        sync_seen();
        return;
    }

    // The Novalis shop teleporter and full case stock use this retail access flag,
    // independently of challenge_mode. Shuffled cases are available in a normal game.
    if (reward_gold_mode()) {
        set32(byte_at(s_disc->level + 0x9Cu), 1);
    }

    /* Use the retail mode flag without importing completed-save inventory or gold upgrades.
     * A disabled option preserves an earned NG+ save. Foreign saves returned above. */
    if (s_start_in_new_game_plus) {
        uint8_t* challenge = byte_at(s_disc->level + 0x11Cu);
        if (get32(challenge) == 0) {
            set32(challenge, 1);
            log_line(OPENRAC_LOG_INFO, "Item randomizer: New Game+ enabled for this slot");
            s_api->play_notice(s_mod, "Item randomizer: New Game+ enabled");
            s_hint_showing = strcmp(s_disc->version, "pal") == 0 ? 150 : 180;
        }
    }

    // Every location, for one this tick has newly had.
    for (size_t i = 0; i < rando_location_count; ++i) {
        // Only locations this seed shuffles.
        if (!s_plan.shuffled[i]) {
            continue;
        }

        const int now = had((int)i);

        // Had since the last tick, and no hook gave its reward.
        if (now && !s_seen[i]) {
            const rando_location* l = &rando_locations[i];

            // The place wrote its own item as owned, and no reward is that item: take it back.
            if ((l->kind == LOC_GIVE || l->kind == LOC_VENDOR || l->kind == LOC_START)
                && *owned(l->key) && !received(l->key)) {
                *owned(l->key) = 0;
            }

            // The player does not hold the reward yet: give it.
            if (!held(s_plan.reward[i])) {
                give_reward((int)i, 0, -1);
            }
        }

        s_seen[i] = (uint8_t)now;
    }

    guard_unowned_bomb_glove();
    // Coordinates just unlocked: their planet's new weapon is for sale here already.
    planet_vendor_stock_sync();
    guard_empty_vendor();
    pickup_banner_tick(reward_phase, reward_load);
    run_notices();
    reward_case_hint_tick();
    kerwan_access_tick();
}

/* ---- loading ---- */

/* Checks a hook's result: 1 when it is in place; 0, after telling the port why the mod fails. */
static int take(int result, const char* point) {
    // The port refused: its API has no such hook point, or another signature.
    if (result != OPENRAC_HOOK_OK) {
        char reason[160];
        snprintf(
            reason,
            sizeof reason,
            "this OpenRAC cannot hook %s (%s): it needs an OpenRAC with the item hook points",
            point,
            result == OPENRAC_HOOK_SIGNATURE ? "its signature is another" : "no such hook point"
        );
        s_api->fail(s_mod, reason);
        return 0;
    }

    return 1;
}

/* Hooks one point (hooks.h's names): this mod's function in place of the game's, the game's kept
 * in `original`. 1 on success. */
#define HOOK(point, fn, original)                                                                  \
    take(                                                                                          \
        s_api->hook(                                                                               \
            s_mod,                                                                                 \
            OPENRAC_RAC1_HOOK_##point,                                                             \
            OPENRAC_RAC1_SIG_##point,                                                              \
            (void*)(fn),                                                                           \
            (void**)(original)                                                                     \
        ),                                                                                         \
        #point                                                                                     \
    )

/* Retail glide input checks Heli-Pack ownership even with the Thruster-Pack equipped.
 * Borrow that flag only during movement; the existing swap/save scopes keep inventory real. */
#include "hoverboard_races.inc"

static void (*s_hero_update)(void);
static void hero_update(void) {
    const int borrow = rando_on() && *owned(ITEM_THRUSTER_PACK) && !*owned(ITEM_HELI_PACK);
    if (borrow) swap_push(owned(ITEM_HELI_PACK), -2);
    hoverboard_race_player(s_hero_update);
    if (borrow) swap_pop();
    thruster_worn();
}

/* Takes every hook point the mod needs; 1 when all are in place, 0 (the port told) when not. */
static int install_hooks(void) {
    if (!take(s_api->hook(s_mod, "rac1.player.update", "void()", (void*)hero_update,
                          (void**)&s_hero_update), "rac1.player.update")) return 0;
    s_gold_case_present = acquisition_case;
    if (!aridia_access_hooks() || !blarg_access_hooks() || !pickup_platform_hooks() || !kalebo_taxi_hooks() || !presentation_hooks() || !acquisition_hooks() || !reward_extra_hooks()) {
        return 0;
    }
    /* The reward presentation, when it takes the dialog and text hooks, routes NPC prompts to
     * the NPC reward text itself; otherwise that text takes them on its own. */
    if (!s_presentation_text) {
        npc_reward_text_hooks();
    }
    /* The bolt multipliers only: an OpenRAC without the hook keeps the game's own bolt values. */
    if ((s_bolt_multiplier > 1 || s_metal_multiplier > 1)
        && s_api->hook(s_mod, OPENRAC_RAC1_HOOK_Moby_CollectBolt, OPENRAC_RAC1_SIG_Moby_CollectBolt,
                       (void*)collect_bolt_hook, (void**)&s_collect_bolt) != OPENRAC_HOOK_OK) {
        log_line(OPENRAC_LOG_WARN, "Bolt multipliers off: this OpenRAC lacks Moby_CollectBolt");
    }
    return HOOK(Vendor_OpenMenu, open_vendor_menu_hook, &s_open_vendor_menu)
           && HOOK(Item_Give, item_give, &s_item_give)
           && HOOK(Planet_Unlock, planet_unlock, &s_planet_unlock)
           && HOOK(Vendor_InitLevelStock, init_level_stock, &s_init_level_stock)
           && HOOK(Vendor_BuildItemList, build_item_list, &s_build_item_list)
           && HOOK(GoldBolts_CountCollected, count_gold_bolts_hook, &s_count_gold_bolts)
           && HOOK(Moby_Infobot_Update, infobot_update, &s_infobot_update)
           && HOOK(Moby_PilotsHelmet_Update, helmet_update, &s_helmet_update)
           && HOOK(Moby_Helga_Update, helga_update, &s_helga_update)
           && HOOK(Moby_BigAl_Update, big_al_prompt_update, &s_big_al_update)
           && HOOK(Moby_Bob_Update, bob_update, &s_bob_update)
           && HOOK(Moby_Edwina_Update, edwina_update, &s_edwina_update)
           && HOOK(Moby_RobotQwark_Update, robot_qwark_update, &s_robot_qwark_update)
           && HOOK(Moby_Class23_Update, o2_pickup_update, &s_o2_pickup_update)
           && HOOK(Moby_Class22_Update, orxon_start_update, &s_orxon_start_update)
           && HOOK(Ammo_ChooseDrop, choose_drop, &s_choose_drop)
           && HOOK(Vendor_MenuUpdate, vendor_menu_update, &s_vendor_menu_update)
           && HOOK(Help_Request, help_request, &s_help_request)
           && HOOK(Ship_InitTransition, ship_transition, &s_ship_transition)
           && take(
               s_api->hook(
                   s_mod,
                   ITEM_RANDOMIZER_HOOK_Save_NewGame,
                   ITEM_RANDOMIZER_SIG_Save_NewGame,
                   (void*)new_game,
                   (void**)&s_new_game
               ),
               ITEM_RANDOMIZER_HOOK_Save_NewGame
           )
           && take(
               s_api->hook(
                   s_mod,
                   ITEM_RANDOMIZER_HOOK_Save_NewGamePlus,
                   ITEM_RANDOMIZER_SIG_Save_NewGamePlus,
                   (void*)new_game_plus,
                   (void**)&s_new_game_plus
               ),
               ITEM_RANDOMIZER_HOOK_Save_NewGamePlus
           )
           && take(s_api->hook(s_mod, ITEM_RANDOMIZER_HOOK_Save_Prepare,
                              ITEM_RANDOMIZER_SIG_Save_Prepare, (void*)save_prepare,
                              (void**)&s_save_prepare), ITEM_RANDOMIZER_HOOK_Save_Prepare)
           && take(s_api->hook(s_mod, ITEM_RANDOMIZER_HOOK_Save_RequestAutosave,
                              ITEM_RANDOMIZER_SIG_Save_RequestAutosave, (void*)request_autosave,
                              (void**)&s_request_autosave), ITEM_RANDOMIZER_HOOK_Save_RequestAutosave)
           && take(s_api->hook(s_mod, ITEM_RANDOMIZER_HOOK_Save_Serialize,
                              ITEM_RANDOMIZER_SIG_Save_Serialize, (void*)serialize_real_inventory,
                              (void**)&s_inventory_serialize), ITEM_RANDOMIZER_HOOK_Save_Serialize);
}

/* Whether the text looks meant as a seed code: twelve letters and digits, hyphens and spaces
 * aside. Used to warn about a code mistyped so that it reads as a word. */
static int looks_like_code(const char* text) {
    int n = 0;

    // Each character must be a letter or digit (counted), a hyphen or a space.
    for (const char* p = text != NULL ? text : ""; *p != 0; ++p) {
        // A letter or digit counts toward the twelve.
        if ((*p >= '0' && *p <= '9') || (*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z')) {
            ++n;
        } else if (*p != '-' && *p != ' ') {
            // Any other character: not a code.
            return 0;
        }
    }

    return n == CODE_CHARS;
}

/* A new random seed (64 bits) from the clock and an address, for a blank seed setting. Not a
 * secure source: a seed only picks a game. */
static uint64_t fresh_seed(void) {
    rando_rng r = {(uint64_t)time(NULL) ^ ((uint64_t)clock() << 32) ^ (uint64_t)(uintptr_t)&r};
    return rando_next(&r);
}

/* The remembered seed, the spoiler log: in the mod's data folder. */
static void write_files(int source) {
    char dir[DIR_SIZE], path[PATH_SIZE];

    // No home folder means nowhere to write; the game plays on without the files.
    if (rando_data_dir(dir, sizeof dir) != 0) {
        log_line(OPENRAC_LOG_WARN, "no data folder for the spoiler log (no home folder)");
        return;
    }

    // A seed rolled just now is remembered, so a blank setting plays the same game next start.
    if (source == SEED_FROM_NEW) {
        rando_join(path, sizeof path, dir, "seed.txt");
        char line[RANDO_CODE_SIZE + 1];
        snprintf(line, sizeof line, "%s\n", s_code);
        rando_write_file(path, line, strlen(line));
    }

    // The spoiler log is a setting; the log line says where it went when it was written whole. The
    // mod's page in the launcher shows it from its store, or says the setting is off.
    static char text[SPOILER_SIZE];
    const int spoil = s_api->setting_bool(s_mod, "spoiler_log");
    const size_t need = spoil ? rando_spoiler(&s_plan, MOD_VERSION, text, sizeof text) : 0;
    char store[PATH_SIZE];
    if (rando_store_dir(store, sizeof store) == 0) {
        rando_join(path, sizeof path, store, RANDO_SPOILER_STORE_RAC1);
        rando_write_spoiler_store(path, s_code, spoil ? text : NULL);
    }
    if (spoil) {
        char name[64];
        snprintf(name, sizeof name, "spoiler-%s.txt", s_code);
        // A code's prefixes (R:, N:, U:) end in a colon, which Windows file names cannot hold.
        for (char* p = name; *p != 0; ++p) {
            if (*p == ':') *p = '_';
        }
        rando_join(path, sizeof path, dir, name);

        // Written, and not cut short for want of room.
        if (rando_write_file(path, text, strlen(text)) == 0 && need <= sizeof text) {
            char line[1300];
            snprintf(line, sizeof line, "spoiler log: %s", path);
            log_line(OPENRAC_LOG_INFO, line);
        }
    }
}

/* Fills the lookup tables of locations by key from the placement. */
static void index_locations(void) {
    // No location is known for any item yet.
    for (int i = 0; i < RANDO_ITEM_COUNT; ++i) {
        s_by_item[i] = -1;
    }

    memset(s_by_infobot, 0xFF, sizeof s_by_infobot);

    // Every shuffled location goes into the table that finds it by its key.
    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_location* l = &rando_locations[i];

        // Only the locations this seed shuffles are hooked.
        if (!s_plan.shuffled[i]) {
            continue;
        }

        // Infobots are found by level and mission; items by id; gold bolts by the check each
        // tick, so they have no entry.
        const int mission = rando_infobot_mission(l);
        if (mission >= 0) {
            s_by_infobot[l->level][mission] = (int)i;
        } else if (l->kind == LOC_GIVE || l->kind == LOC_VENDOR || l->kind == LOC_START) {
            s_by_item[l->key] = (int)i;
        }
    }
}

/* What this game plays by, for a party it hosts: the seed code, which carries the settings, and the
 * words for a player. */
static void publish_rules(void) {
    static const struct {
        int pool;
        const char* name;
    } k_pools[] = {
        {POOL_GADGETS, "gadgets"},
        {POOL_WEAPONS, "weapons"},
        {POOL_VENDOR, "the vendor"},
        {POOL_GOLD, "gold bolts"},
        {POOL_PLANETS, "infobots"},
        {POOL_GOLD_WEAPONS, "gold-weapon cases"},
        {POOL_NPC_INFOBOTS, "NPC coordinates"},
    };

    char text[160];
    int at =
        snprintf(text, sizeof text, "Logic: %s", rando_difficulty_name(s_plan.settings.difficulty));

    // Only what this seed shuffles.
    for (size_t i = 0; i < sizeof k_pools / sizeof k_pools[0]; ++i) {
        if ((s_plan.settings.pools & k_pools[i].pool) != 0) {
            at += snprintf(text + at, sizeof text - (size_t)at, "\nShuffles %s", k_pools[i].name);
        }
    }

    s_api->party_rules_publish(s_mod, s_code, (uint32_t)strlen(s_code), text);
}

/* Plays the placement of `settings`: the solver finds one for every setting, the same on every
 * computer. 1 when it did. */
static int play_settings(const rando_settings* settings) {
    if ((settings->pools & POOL_ITEMS) && !menu_save_host(s_api)) return 0;
    if (rando_solve(settings, &s_plan) != 0) {
        return 0;
    }

    rando_encode(&s_plan.settings, s_code);
    index_locations();
    return 1;
}

/* The host's rules reached this game: its seed's placement in place of this game's; none, the party
 * went, and this game's own is back. A game in a level starts from what it has there. */
static void on_party_rules(void* user, const void* data, uint32_t size) {
    (void)user;
    char line[96];

    if (data == NULL) {
        if (s_following) {
            s_following = 0;
            play_settings(&s_own_settings);

            // What is had now is not news for this placement's check each tick.
            if (s_api->loaded_level() >= 0) {
                sync_seen();
            }

            log_line(OPENRAC_LOG_INFO, "out of the party: this game's own seed counts again");
        }

        return;
    }

    /* 0 bytes: this game took over as the party's host. It keeps playing the party's seed. */
    if (size == 0) {
        return;
    }

    char code[RANDO_CODE_SIZE];
    rando_settings host;

    if (size >= sizeof code
        || (memcpy(code, data, size), code[size] = 0, !rando_decode(code, &host))) {
        log_line(OPENRAC_LOG_WARN, "the host's seed cannot be read here");
        return;
    }

    if (!play_settings(&host)) {
        log_line(OPENRAC_LOG_ERROR, "no placement for the host's seed");
        return;
    }

    s_following = 1;

    if (s_api->loaded_level() >= 0) {
        sync_seen();
    }

    snprintf(line, sizeof line, "in a party: playing the host's seed %s", s_code);
    log_line(OPENRAC_LOG_INFO, line);
}

/* The start-up log line: the seed, where it came from, the difficulty, the disc and how many
 * placements were tried. */
static void log_start_up(int source) {
    char line[256];
    static const char* const k_sources[] =
        {"", "from the code", "from the word", "remembered", "new"};
    snprintf(
        line,
        sizeof line,
        "seed %s (%s), %s: %d placement%s tried%s",
        s_code,
        k_sources[source],
        rando_difficulty_name(s_plan.settings.difficulty),
        s_plan.attempts,
        s_plan.attempts == 1 ? "" : "s",
        s_new_game_only ? ", new games only" : ""
    );
    log_line(OPENRAC_LOG_INFO, line);
}

/* ---- the entry point ---- */

/* The port calls this once when the mod loads, on the game's thread: picks the disc, reads the
 * settings, makes the placement, takes the hook points and writes the files. Returns 0 on
 * success; 1 (after api->fail told the port why) when the mod cannot run. */
int rac1_mod_load(const openrac_api* api, openrac_mod* mod) {
    s_api = api;
    s_hint_showing = 0;
    s_mod = mod;
    s_disc = NULL;
    s_notice_count = 0;
    s_notice_hold = 0;

    // Only Ratchet & Clank.
    if (strcmp(api->game, "rac1") != 0) {
        api->fail(mod, "the item randomizer is for Ratchet & Clank (rac1)");
        return 1;
    }

    // The disc row for the game's version; the table has one row per version.
    for (size_t i = 0; i < sizeof k_rando_discs / sizeof k_rando_discs[0]; ++i) {
        // The disc table's row for the game's version.
        if (strcmp(api->version, k_rando_discs[i].version) == 0) {
            s_disc = &k_rando_discs[i];
        }
    }

    // A version with no row has no addresses to work with.
    if (s_disc == NULL) {
        char reason[96];
        snprintf(
            reason, sizeof reason, "the item randomizer does not know this disc (%s)", api->version
        );
        api->fail(mod, reason);
        return 1;
    }

    // The settings and the seed.
    char dir[DIR_SIZE], path[PATH_SIZE], remembered[64] = "";
    int have_remembered = 0;

    // The remembered seed, when the data folder exists and holds one.
    if (rando_data_dir(dir, sizeof dir) == 0) {
        rando_join(path, sizeof path, dir, "seed.txt");
        have_remembered = rando_read_file(path, remembered, sizeof remembered) == 0;
    }

    const rando_options options = {
        api->setting_string(mod, "seed"),
        api->setting_bool(mod, "shuffle_weapons"),
        api->setting_bool(mod, "shuffle_gadgets"),
        api->setting_bool(mod, "shuffle_gold_bolts"),
        api->setting_bool(mod, "shuffle_infobots"),
        api->setting_bool(mod, "shuffle_vendor"),
        1, /* the start kept unless starting_weapons names another choice */
        api->setting_string(mod, "difficulty"),
        api->setting_bool(mod, "shuffle_gold_weapons"),
        reward_save_host(api) != NULL,
        api->setting_bool(mod, "shuffle_items"),
        api->setting_bool(mod, "random_starting_planet"),
        api->setting_string(mod, "starting_weapons"),
        api->setting_bool(mod, "gold_bolt_progression"),
        !api->setting_bool(mod, "shuffle_packs"),
        !api->setting_bool(mod, "shuffle_helmets"),
        !api->setting_bool(mod, "shuffle_boots"),
        api->setting_bool(mod, "shuffle_skill_points"),
        api->setting_string(mod, "vendor_logic"),
        api->setting_string(mod, "progressive_weapons"),
        api->setting_string(mod, "progressive_packs"),
        api->setting_string(mod, "progressive_nanotech"),
        (int)api->setting_int(mod, "pack_size_gold_bolts"),
    };
    rando_settings settings;
    const int source =
        rando_settings_of(&options, have_remembered ? remembered : NULL, fresh_seed(), &settings);

    // A Going Commando code ("C" prefix) carries that game's settings, none of this one's.
    if (settings.rac2_code) {
        api->fail(mod, "This seed code is a Going Commando code (it starts with C): use it in "
                       "Going Commando, or clear the Seed setting.");
        return 1;
    }

    if ((settings.random_start || (settings.pools & (POOL_GOLD_WEAPONS | POOL_NPC_INFOBOTS | POOL_ITEMS)))
        && !reward_save_host(api)) {
        api->fail(
            mod, "This seed needs OpenRAC 1.16 save-data support."
        );
        return 1;
    }
    if (reward_save_host(api)) {
        reward_save_host(api)->on_save_data(mod, reward_save_changed, NULL);
    }

    // The solver finds a placement for every setting; this is a bug if it ever happens.
    if (rando_solve(&settings, &s_plan) != 0) {
        api->fail(mod, "no placement for these settings (please report them)");
        return 1;
    }

    rando_encode(&s_plan.settings, s_code);

    // A word that looks like a code is probably a mistyped code: say so, as it plays another game.
    if (source == SEED_FROM_WORD && looks_like_code(options.seed)) {
        log_line(
            OPENRAC_LOG_WARN,
            "the seed setting looks like a seed code but is not one (a character mistyped, or a "
            "code "
            "from before version 2?): it is read as a word, so this is not the shared game"
        );
    }

    index_locations();
    s_msg_string = (uint32_t (*)(int32_t))api->function(s_disc->msg_string);
    s_vendor_hints = api->setting_bool(mod, "vendor_hints");

    s_own_settings = s_plan.settings;
    s_own_tag = rando_seed_tag(s_code);
    s_new_game_only = api->setting_bool(mod, "new_game_only");
    s_bolt_pack = (int)api->setting_int(mod, "pack_size_bolts");
    s_bolt_multiplier = (int)api->setting_int(mod, "bolt_multiplier");
    s_metal_multiplier = (int)api->setting_int(mod, "metal_bolt_multiplier");
    if (s_bolt_multiplier < 1) s_bolt_multiplier = 1;
    if (s_metal_multiplier < 1) s_metal_multiplier = 1;
    if (s_bolt_pack < 0) s_bolt_pack = 0;
    s_start_in_new_game_plus = api->setting_bool(mod, "start_in_new_game_plus");
    s_in_new_game_plus = 0;
    s_told = -1;
    s_told_tag = 0;
    s_following = 0;
    // A port with party rules may yet bring a host's seed that shuffles something.
    const int rules = api->api_minor >= 14;

    // With no pool shuffled the mod changes nothing, so it hooks nothing.
    if (s_plan.settings.pools != 0 || rules) {
        // The port refused a hook point; it has been told why, so the mod does not run.
        if (!menu_init() || !install_hooks() || (s_menu_save && !menu_hooks())) {
            return 1;
        }

        return_ship_init();
        api->on_frame(mod, each_tick, NULL);
    }

    if (rules) {
        publish_rules();
        api->on_party_rules(mod, on_party_rules, NULL);
    }

    log_start_up(source);
    write_files(source);
    return 0;
}
