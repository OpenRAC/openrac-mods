/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: the item randomizer's library as the port loads it (src/rac2/rac2.c), against a
 * host table and game memory of the test's own. The test's game functions do to the owned bytes
 * what the routines named in rac2.c's header do: GiveInventoryItem sets an item's owned and new
 * bytes when it is not owned; a giver gives its item while its owned byte is clear, then puts it in
 * the hero's hand (EquipItem); the vendor lists the weapons it stocks that are not owned, and one
 * ammunition row.
 *
 * Run with the library's path: rac2_load_test <item_randomizer.dylib|.so|.dll>.
 */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "discs2.h"
#include "openrac/openrac_mod.h"
#include "rando2.h"

#if defined(_WIN32)
#include <windows.h>
static void* open_library(const char* path) {
    return (void*)LoadLibraryA(path);
}
static void* symbol(void* lib, const char* name) {
    return (void*)GetProcAddress((HMODULE)lib, name);
}
static void set_env(const char* k, const char* v) {
    _putenv_s(k, v);
}
#else
#include <dlfcn.h>
static void* open_library(const char* path) {
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}
static void* symbol(void* lib, const char* name) {
    return dlsym(lib, name);
}
static void set_env(const char* k, const char* v) {
    setenv(k, v, 1);
}
#endif

static int s_failures;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c);                                \
            ++s_failures;                                                                          \
        }                                                                                          \
    } while (0)

static const r2_disc* s_disc;
static uint32_t vendor_root(void);
#define OWNED (s_disc->owned)
#define NEW_FLAG (s_disc->new_flag)
#define MARK_TAG (s_disc->progress + 0xC0u)
#define MARK_BITS (s_disc->progress + 0xC4u)
#define MEMORY_SIZE 0x00300000u
#define BASE_HOOKS 25 /* Gameplay hooks; logging-only check hooks are deferred. */

static uint8_t* s_memory;
static char s_failed[256];
static char s_notice[256];
static const char* s_seed = "going commando";
static const char* s_start = "vanilla";
static const char* s_shack = "L1+R1+L2+R2+Start";
static int s_new_game_only;
static int s_platinum, s_platinum_progression = 1, s_megacorp, s_gadgetron, s_challenges, s_races, s_arenas;
static int s_wupash, s_multiplier, s_kills, s_extend, s_revisit, s_arena_xp;
static int s_weapon_xp = 100, s_nanotech_xp = 100, s_raritanium = 1;

typedef struct hooked {
    const char* name;
    void* replacement;
} hooked;
static hooked s_hooks[96];
static int s_hook_count;
static openrac_frame_fn s_frame;
static openrac_play_status s_status;
static openrac_pad_fn s_pad;
static int s_travelled = -1;
static int s_shack_start, s_travel_refused, s_unlock_missing, s_trigger_missing;
static int s_unlocked = -1;
static uint32_t s_map; /* the planets the game put on the ship's map */
static int s_coords;

static uint32_t get32(uint32_t a) {
    uint32_t v;
    memcpy(&v, s_memory + a, 4);
    return v;
}
static void set32(uint32_t a, uint32_t v) {
    memcpy(s_memory + a, &v, 4);
}

/* ---- the test's game ---- */

static void game_give(int32_t id) {
    if (s_memory[OWNED + (uint32_t)id] == 0) {
        s_memory[OWNED + (uint32_t)id] = 1;
        s_memory[NEW_FLAG + (uint32_t)id] = 1;
    }
}

static int s_equipped = -1;
static int32_t game_equip(int32_t id) {
    s_equipped = id;
    return 1;
}

static void game_unlock(int32_t level) {
    s_unlocked = level;
    s_map |= (uint32_t)1 << level;
}

/* What the game saw: boosts at its collection progress, parts at the Hypnotist, the Hypnomatic
 * at a part's pickup. */
static int s_boosts_seen = -1, s_parts_seen = -1, s_hypnomatic_seen = -1;
static uint32_t s_flag_watched; /* a weapon version's flag the game's collection update saw */
static int s_flag_seen = -1;
static void game_progress(void) {
    s_flag_seen = s_flag_watched != 0 ? s_memory[s_flag_watched] : -1;
    s_boosts_seen = 0;
    for (uint32_t k = 0; k < R2_NANOTECH_COUNT; ++k) {
        s_boosts_seen += s_memory[s_disc->nanotech + k] != 0;
    }
}
static void game_maker(uint32_t moby) {
    (void)moby;
    s_parts_seen = (s_memory[s_disc->parts] != 0) + (s_memory[s_disc->parts + 2] != 0)
                   + (s_memory[s_disc->parts + 5] != 0);
}
static void game_part(uint32_t moby) {
    (void)moby;
    s_hypnomatic_seen = s_memory[OWNED + R2_HYPNOMATIC];
}
/* The wrench sellers sell the next level to a wrench at theirs. */
static void game_tabora_wrench(uint32_t moby) {
    (void)moby;
    if (s_memory[s_disc->subid + 10] == 0x0A) {
        s_memory[s_disc->subid + 10] = 0x4A;
    }
}
/* The hero's update (rac2.player.update): what the Heli-Pack's owned byte is while it runs. */
static int s_heli_seen = -1;
static void game_hero_update(void) {
    s_heli_seen = s_memory[s_disc->owned + R2_HELI_PACK];
}

/* Aranos Prison's plumber (item_seller_update): a purchase writes the Qwark Statuette's owned byte. */
static int s_plumber_buy, s_plumber_saw = -1;
static void game_plumber(int32_t moby) {
    (void)moby;
    s_plumber_saw = s_memory[s_disc->owned + R2_QWARK_STATUETTE];
    if (s_plumber_buy && !s_memory[s_disc->owned + R2_QWARK_STATUETTE]) {
        s_memory[s_disc->owned + R2_QWARK_STATUETTE] = 1;
    }
    s_plumber_buy = 0;
}

/* Todano's trader (UpdateTodanoItemTradeNpc): a trade takes the Qwark Statuette, then gives the
 * Armor Magnetizer (GiveInventoryItem). */
static void give(int id);
static int s_trade, s_trader_saw = -1;
static void game_trader(uint32_t moby) {
    (void)moby;
    s_trader_saw = s_memory[s_disc->owned + R2_ARMOR_MAGNETIZER];
    if (s_trade && s_memory[s_disc->owned + R2_QWARK_STATUETTE] && !s_memory[s_disc->owned + R2_ARMOR_MAGNETIZER]) {
        s_memory[s_disc->owned + R2_QWARK_STATUETTE] = 0;
        give(R2_ARMOR_MAGNETIZER);
    }
    s_trade = 0;
}

/* The game's New Game (rac2.save.new_game). */
static void game_new_game(void) {}

/* A reward trigger (rac2.moby.item_reward_trigger.update): what it sees of Maktar's byte of the
 * map at its update, and the scene's unlock it then makes (-1 none). */
static void* hook_named(const char* name);
static int s_trigger_saw = -1, s_trigger_unlock = -1;
static void game_trigger(uint32_t moby) {
    (void)moby;
    s_trigger_saw = s_memory[s_disc->map + 2u];
    if (s_trigger_unlock >= 0) {
        ((void (*)(int32_t))hook_named("rac2.planet.unlock"))(s_trigger_unlock);
    }
}
static void game_prison_wrench(uint32_t moby) {
    (void)moby;
    if (s_memory[s_disc->subid + 10] == 0x4A) {
        s_memory[s_disc->subid + 10] = 0x4B;
    }
}

static int32_t game_platinum(void) {
    return 7; /* the game's own count: never the mod's with platinum bolts shuffled */
}

/* The Megacorp vendor's stock: what it sells from which level (the game's table). */
static const struct { int item, level; } k_megacorp[] = {
    {R2_CHOPPER, 1}, {R2_BLITZ_GUN, 1}, {R2_PULSE_RIFLE, 3}, {R2_MINITURRET_GLOVE, 3},
    {R2_SEEKER_GUN, 4}, {R2_SYNTHENOID, 6}, {R2_LAVA_GUN, 8}, {R2_BOUNCER, 8},
};
static void game_vendor_build(int32_t hide) {
    (void)hide;
    const uint32_t root = vendor_root();
    int n = 0;
    for (size_t k = 0; k < sizeof k_megacorp / sizeof k_megacorp[0]; ++k) {
        if (k_megacorp[k].level <= s_status.level && !s_memory[OWNED + (uint32_t)k_megacorp[k].item]) {
            const int32_t e[6] = {k_megacorp[k].item, 0, 0x100 + k_megacorp[k].item, 0, 0, 0};
            memcpy(s_memory + root + 0x140u + (uint32_t)n++ * 0x18u, e, sizeof e);
        }
    }
    const int32_t ammo[6] = {R2_LANCER, 1, 0x47, 0, 0, 0};
    memcpy(s_memory + root + 0x140u + (uint32_t)n++ * 0x18u, ammo, sizeof ammo);
    set32(root + 0x740u, (uint32_t)n);
}
static int32_t game_vendor_price(void) {
    const uint32_t root = vendor_root();
    int32_t e[6];
    memcpy(e, s_memory + root + 0x140u + get32(root + 0x80u) * 0x18u, sizeof e);
    return 1000 + s_memory[s_disc->subid + (uint32_t)e[0]];
}

static int s_kill_multiplier = -1;
static void game_kill(uint32_t moby, int32_t type) {
    (void)moby, (void)type;
    s_kill_multiplier = s_memory[s_disc->multiplier];
}
static void game_level_up(int32_t item) {
    s_memory[s_disc->subid + (uint32_t)item] += 1;
}
/* The game's colours of an item: its experience bar blue, purple in challenge mode. */
static void game_item_colors(int32_t id, uint32_t first, uint32_t second, uint32_t tint) {
    (void)id, (void)tint;
    const uint32_t purple = 0x60664088u;
    memcpy(s_memory + first, &purple, 4);
    memcpy(s_memory + second, &purple, 4);
}
/* help_show_message_for_id and value_set_entry_by_index, through openrac_api.function. */
static int s_message_item = -1, s_message_text = -1;
static void game_upgrade_message(int32_t item) {
    s_message_item = item;
}
static void game_set_message(int32_t text, int32_t arg) {
    (void)arg;
    s_message_text = text;
}
/* The game's texts (Text_ById): a weapon record's name 0x1000 + its item, its description 0x2000 +
 * the item ("Item<n>", "Desc<n>"), a seller's prompt, the spaceship menus' reward line; the port's
 * eight slots for a mod's texts (0x7F10..0x7F17). */
#define TEXT_BASE 0x002E0000u
#define TEXT_SLOTS_BASE 0x002F0000u
#define PROMPT_TEXT 0x27A0
static int s_text_ring;
/* rac2.arena.prize: the challenge's prize, as the menu asks it. */
static int32_t game_arena_prize(int32_t challenge) {
    return 1000 + challenge;
}

static int32_t game_text(int32_t id) {
    if (id >= 0x7F10 && id < 0x7F18) {
        return (int32_t)(TEXT_SLOTS_BASE + (uint32_t)(id - 0x7F10) * 96u);
    }
    char text[128];
    if (id == 0x2FDB || id == 0xEFF || id == 0x2E71) {
        /* Feltzin's first challenge's description: longer than a slot, as Hrugis Cloud's is */
        snprintf(text, sizeof text, "Story%0*d", 110, 0);
    } else if (id == 0x2FDF) {
        snprintf(text, sizeof text, "Race"); /* Feltzin's race's description (NTSC) */
    } else if (id >= 0x1000 && id < 0x1000 + R2_ITEM_COUNT) {
        snprintf(text, sizeof text, "Item%d", id - 0x1000);
    } else if (id >= 0x2000 && id < 0x2000 + R2_ITEM_COUNT) {
        snprintf(text, sizeof text, "Desc%d", id - 0x2000);
    } else if (id == PROMPT_TEXT) {
        snprintf(text, sizeof text, "Buy the Item%d for %%d bolts?", R2_THERMANATOR);
    } else if (id == 0x2F46 || id == 0xE6B || id == 0x2DDC) {
        snprintf(text, sizeof text, "You have earned the \x0cItem%d\x08", R2_ELECTROLYZER); /* Maktar's arena */
    } else if (id == 0x2F96 || id == 0xEBB || id == 0x2E2C) {
        snprintf(text, sizeof text, "You have earned the \x0cItem%d\x08", R2_GRAVITY_BOOTS); /* Joba's arena */
    } else if (id == 0x2F97 || id == 0xEBC || id == 0x2E2D) {
        snprintf(text, sizeof text, "You have earned the \x0cItem%d\x08", R2_INFILTRATOR);
    } else if (id == 0x27CF || id == 0x1321) {
        snprintf(text, sizeof text, "\x12 Buy transmission for %%d bolts."); /* Notak's worker bots */
    } else if (id == 0x27CE || id == 0x1320) {
        snprintf(text, sizeof text, "You need %%d bolts for the transmission.");
    } else if (id == 0x129F) {
        snprintf(text, sizeof text, "You got the \x0cItem%d\x08!", R2_MAPPER); /* the Mothership beaten */
    } else if (id == 0x1292) {
        snprintf(text, sizeof text, "You got a \x0cHypnomatic\x08 Part!");
    } else if (id == 0x124A) {
        snprintf(text, sizeof text, "You got a \x0cNanoboost\x08!");
    } else if (id == 0x124B) {
        snprintf(text, sizeof text, "You got a \x0cPlatinum Bolt\x08!");
    } else if (id == 0x27D6 || id == 0x1328) {
        snprintf(text, sizeof text, "\x12 Buy Captain Qwark action figure for %%d bolts."); /* the plumber */
    } else if (id == 0x27D5 || id == 0x1327) {
        snprintf(text, sizeof text, "You need %%d bolts for \x01 the Captain Qwark action figure.");
    } else if (id == 0x27DE || id == 0x1330) {
        snprintf(text, sizeof text, "You need 16 \x0cMoonstones\x08 for the \x0cHypnomatic\x08 part."); /* the Mystic */
    } else if (id == 0x27DF || id == 0x1331) {
        snprintf(text, sizeof text, "\x12 Trade 16 \x0cMoonstones\x08 for \x0cHypnomatic\x08 part.");
    } else if (id == 0x27D8 || id == 0x132A) {
        snprintf(text, sizeof text, "\x12 Buy telescreen transmission for %%d bolts"); /* Smolg's seller */
    } else if (id == 0x27D7 || id == 0x1329) {
        snprintf(text, sizeof text, "You need %%d bolts for telescreen transmission");
    } else if (id == 0x27BB || id == 0x130D) {
        snprintf(text, sizeof text, "\x12 Buy \x0cItem%d\x08 for %%d bolts", R2_LEVITATOR); /* Shady's prompt */
    } else if (id == 0x27D9 || id == 0x132B) {
        snprintf(text, sizeof text, "You need %%d more \x0cItem%d\x08 parts.", R2_HYPNOMATIC);
    } else if (id == 0x27B0 || id == 0x1302) {
        snprintf(text, sizeof text, "Sabotage the Thugs-4-Less Jamming Array"); /* Maktar's portal */
    } else if (id == 0x27ED || id == 0x133F) {
        snprintf(text, sizeof text, "Defeat the Thug Mothership above Damosel with Giant Clank"); /* longer still */
    } else if (id == 0x3100) {
        snprintf(text, sizeof text, "Wrench Upgrade"); /* the wrench upgrade's help: its title */
    } else if (id == 0x3101) {
        snprintf(text, sizeof text, "Your wrench has been upgraded!");
    } else if (id == 0x3102) {
        snprintf(text, sizeof text, "Your wrench now does more damage!");
    } else if (id == 0x3000) {
        snprintf(text, sizeof text, "Win the Item%d", R2_ELECTROLYZER); /* an arena challenge's title */
    } else if (id == 0x2FE0 || id == 0xF04 || id == 0x2E76) {
        snprintf(text, sizeof text, "Reward: %%d bolts");
    } else {
        snprintf(text, sizeof text, "T%X", (unsigned)id);
    }
    const uint32_t at = TEXT_BASE + (uint32_t)(s_text_ring++ % 16) * 128u;
    snprintf((char*)s_memory + at, 128, "%s", text);
    return (int32_t)at;
}
static openrac_gaddr host_relocate_level(int level, openrac_gaddr a) {
    (void)level;
    return a;
}
static const char* text_at(int32_t at) {
    return at > 0 ? (const char*)s_memory + at : "";
}

static void* host_function(const char* name) {
    if (strcmp(name, "func_00288FB8") == 0 || strcmp(name, "func_002898E8") == 0
        || strcmp(name, "func_002899F8") == 0) {
        return (void*)game_text;
    }
    const char* message = strcmp(s_disc->version, "pal") == 0     ? "FUN_00288E20"
                          : strcmp(s_disc->version, "ntsc2") == 0 ? "FUN_00288F30"
                                                                  : "func_00288508";
    const char* set = strcmp(s_disc->version, "pal") == 0     ? "FUN_002B1588"
                      : strcmp(s_disc->version, "ntsc2") == 0 ? "FUN_002B1880"
                                                              : "func_002B0A18";
    return strcmp(name, message) == 0 ? (void*)game_upgrade_message
           : strcmp(name, set) == 0   ? (void*)game_set_message
                                      : NULL;
}

static void* hook_named(const char* name) {
    for (int i = 0; i < s_hook_count; ++i) {
        if (strcmp(s_hooks[i].name, name) == 0) {
            return s_hooks[i].replacement;
        }
    }
    return NULL;
}

static void give(int id) {
    ((void (*)(int32_t))hook_named("rac2.item.give"))(id);
}

static int32_t equip(int id) {
    return ((int32_t (*)(int32_t))hook_named("rac2.item.equip"))(id);
}

static int s_giver_item;
static int s_saw;
static void game_giver(uint32_t moby) {
    (void)moby;
    s_saw = s_memory[OWNED + (uint32_t)s_giver_item];
    if (s_saw == 0) {
        give(s_giver_item);
        equip(s_giver_item);
    }
}

/* Barlow's inventor (UpdateBarlowItemVendor), as the game has it: at its first update the elevator up
 * when the Thermanator is owned, and the inventor deleted (moby_mark_spawned: state 0xFD), else for
 * sale; a purchase gives the Thermanator when it is not owned, then raises the elevator all the same
 * and deletes the inventor. */
#define MOBY_BASE 0x002C0000u
#define INVENTOR_SLOT 5u
#define ELEVATOR_SLOT 9u
#define ELEVATOR_UID 101
static int s_buy;
static void elevator_raise_game(void) {
    const uint32_t elevator = MOBY_BASE + ELEVATOR_SLOT * 0x100u;
    s_memory[elevator + 0x20u] = 2;
    s_memory[elevator + 0xBCu] = 1; /* its group's trigger (moby_set_byte_on_group) */
    set32(get32(elevator + 0x68u) + 0x9Cu, 0);
    s_memory[s_disc->collected_a + 0x464u + ELEVATOR_UID] = 0;
    s_memory[s_disc->collected_b + 0x464u + ELEVATOR_UID] = 0;
    s_memory[s_disc->nibbles + (ELEVATOR_UID >> 1) + (get32(s_disc->map_index) << 10)] &= 0x8Fu;
}
static char s_prompt_seen[96];
static void game_inventor(uint32_t moby) {
    int32_t (*text)(int32_t) = (int32_t (*)(int32_t))hook_named("rac2.text.by_id");
    if (text != NULL) {
        snprintf(s_prompt_seen, sizeof s_prompt_seen, "%s", text_at(text(PROMPT_TEXT)));
    }
    if (s_memory[moby + 0x20u] == 0) {
        if (s_memory[OWNED + R2_THERMANATOR]) {
            elevator_raise_game();
            s_memory[moby + 0x20u] = 0xFDu;
        } else {
            s_memory[moby + 0x20u] = 2;
        }
    } else if (s_memory[moby + 0x20u] == 2 && s_buy) {
        s_buy = 0;
        if (!s_memory[OWNED + R2_THERMANATOR]) {
            give(R2_THERMANATOR);
        }
        elevator_raise_game();
        s_memory[moby + 0x20u] = 0xFDu;
    }
}
/* As OpenRAC has it: no slot for a moby the game deleted (state 0x80 and up). */
static int host_moby_slot_of(openrac_gaddr moby) {
    return moby >= MOBY_BASE && moby < MOBY_BASE + 0x10000u && s_memory[moby + 0x20u] < 0x80u
               ? (int)((moby - MOBY_BASE) / 0x100u)
               : -1;
}
/* The level's mobys moby_list gives: these slots, each with its class and its state byte. */
static int s_moby_slots[4];
static int s_moby_classes[4];
static int s_moby_count;
static float s_hero_at[3] = {0.0f, 0.0f, 0.0f}; /* hero_pose's position */
static int s_hero_state;                         /* and state (63 to 95: Clank) */
static int host_hero_pose(openrac_pose* out) {
    out->position[0] = s_hero_at[0], out->position[1] = s_hero_at[1], out->position[2] = s_hero_at[2];
    out->health = 15;
    out->state = s_hero_state;
    return OPENRAC_HOOK_OK;
}

static int host_moby_list(openrac_moby* out, int max) {
    for (int k = 0; k < s_moby_count && k < max; ++k) {
        memset(&out[k], 0, sizeof out[k]);
        out[k].size = sizeof out[k];
        out[k].slot = s_moby_slots[k];
        out[k].key = s_moby_slots[k];
        out[k].oclass = s_moby_classes[k];
        out[k].state = s_memory[MOBY_BASE + (uint32_t)s_moby_slots[k] * 0x100u + 0x20u];
    }
    return s_moby_count;
}

/* ---- the host ---- */

static char s_logged[4096]; /* the log's lines since the last clear, one a line */
static void host_log(openrac_mod* mod, int level, const char* text) {
    (void)mod, (void)level;
    const size_t used = strlen(s_logged);
    snprintf(s_logged + used, sizeof s_logged - used, "%s\n", text);
}
static void host_fail(openrac_mod* mod, const char* reason) {
    (void)mod;
    snprintf(s_failed, sizeof s_failed, "%s", reason);
}
static int s_show_rewards = 1; /* Show what places give */
static int s_boldan_any_hour; /* Boldan Nanotech at any hour */
static int s_item_puzzles_on; /* Item puzzles win when started */
static int s_skip_clank;      /* Skip Clank sections */
static int setting_bool(openrac_mod* mod, const char* key) {
    (void)mod;
    static const struct { const char* key; int* value; } k[] = {
        {"new_game_only", &s_new_game_only},
        {"shuffle_platinum_bolts", &s_platinum},
        {"platinum_bolt_progression", &s_platinum_progression},
        {"randomize_megacorp_vendor", &s_megacorp},
        {"randomize_gadgetron_vendor", &s_gadgetron},
        {"extra_spaceship_challenge_locations", &s_challenges},
        {"extra_hoverbike_race_locations", &s_races},
        {"extra_arena_challenge_locations", &s_arenas},
        {"skip_wupash_nebula", &s_wupash},
        {"enable_bolt_multiplier", &s_multiplier},
        {"no_kill_reward_degradation", &s_kills},
        {"no_revisit_reward_change", &s_revisit},
        {"no_arena_reward_degradation", &s_arena_xp},
        {"extend_weapon_progression", &s_extend},
        {"start_at_ship_shack", &s_shack_start},
        {"shuffle_coordinates", &s_coords},
        {"rac2_show_rewards", &s_show_rewards},
        {"boldan_nanotech_any_hour", &s_boldan_any_hour},
        {"item_puzzles", &s_item_puzzles_on},
        {"skip_clank_sections", &s_skip_clank},
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
        if (strcmp(key, k[i].key) == 0) {
            return *k[i].value;
        }
    }
    return strcmp(key, "spoiler_log") == 0 || strcmp(key, "shuffle_gadgets") == 0
           || strcmp(key, "shuffle_weapons") == 0;
}
static int64_t setting_int(openrac_mod* mod, const char* key) {
    (void)mod;
    return strcmp(key, "weapon_xp_multiplier") == 0     ? s_weapon_xp
           : strcmp(key, "nanotech_xp_multiplier") == 0 ? s_nanotech_xp
           : strcmp(key, "raritanium_multiplier") == 0  ? s_raritanium
                                                         : 0;
}
static double setting_float(openrac_mod* mod, const char* key) {
    (void)mod, (void)key;
    return 0;
}
static const char* setting_string(openrac_mod* mod, const char* key) {
    (void)mod;
    if (strcmp(key, "seed") == 0) {
        return s_seed;
    }
    if (strcmp(key, "rac2_starting_weapons") == 0) {
        return s_start;
    }
    if (strcmp(key, "ship_shack_buttons") == 0) {
        return s_shack;
    }
    return strcmp(key, "difficulty") == 0 ? "standard" : "";
}
static int hook_missing(const char* name) {
    return (s_unlock_missing && strcmp(name, "rac2.planet.unlock") == 0)
           || (s_trigger_missing && strcmp(name, "rac2.moby.item_reward_trigger.update") == 0);
}
/* hook_entry (mod API 1.21): null for a hook point this OpenRAC lacks, and no failure. */
static void* host_hook_entry(const char* name, const char* signature) {
    (void)signature;
    return hook_missing(name) ? NULL : (void*)host_hook_entry;
}
static int host_hook(openrac_mod* mod, const char* name, const char* signature, void* replacement,
                     void** original) {
    (void)signature;
    if (hook_missing(name)) {
        // As OpenRAC does: a mod that asks for a hook point the port lacks is not loaded.
        host_fail(mod, "this OpenRAC has no hook point");
        return OPENRAC_HOOK_UNKNOWN;
    }
    CHECK(s_hook_count < 96);
    s_hooks[s_hook_count].name = name;
    s_hooks[s_hook_count].replacement = replacement;
    ++s_hook_count;
    *original = strcmp(name, "rac2.item.give") == 0                    ? (void*)game_give
                : strcmp(name, "rac2.item.equip") == 0                 ? (void*)game_equip
                : strcmp(name, "rac2.collectibles.platinum_count") == 0 ? (void*)game_platinum
                : strcmp(name, "rac2.vendor.build_list") == 0          ? (void*)game_vendor_build
                : strcmp(name, "rac2.vendor.price") == 0               ? (void*)game_vendor_price
                : strcmp(name, "rac2.combat.count_kill") == 0          ? (void*)game_kill
                : strcmp(name, "rac2.weapon.level_up") == 0            ? (void*)game_level_up
                : strcmp(name, "rac2.planet.unlock") == 0              ? (void*)game_unlock
                : strcmp(name, "rac2.hero.update_collection_progress") == 0 ? (void*)game_progress
                : strcmp(name, "rac2.moby.hypnomatic_maker.update") == 0 ? (void*)game_maker
                : strcmp(name, "rac2.moby.hypnomatic_part.update") == 0 ? (void*)game_part
                : strcmp(name, "rac2.moby.tabora_wrench.update") == 0  ? (void*)game_tabora_wrench
                : strcmp(name, "rac2.moby.prison_wrench.init") == 0    ? (void*)game_prison_wrench
                : strcmp(name, "rac2.save.new_game") == 0              ? (void*)game_new_game
                : strcmp(name, "rac2.player.update") == 0              ? (void*)game_hero_update
                : strcmp(name, "rac2.moby.thermanator_seller.update") == 0 ? (void*)game_inventor
                : strcmp(name, "rac2.text.by_id") == 0                 ? (void*)game_text
                : strcmp(name, "rac2.arena.prize") == 0                ? (void*)game_arena_prize
                : strcmp(name, "rac2.moby.prison_plumber.update") == 0 ? (void*)game_plumber
                : strcmp(name, "rac2.moby.todano_trader.update") == 0  ? (void*)game_trader
                : strcmp(name, "rac2.moby.item_reward_trigger.update") == 0 ? (void*)game_trigger
                : strcmp(name, "rac2.item.colors") == 0                ? (void*)game_item_colors
                                                                        : (void*)game_giver;
    return OPENRAC_HOOK_OK;
}
static int host_on_frame(openrac_mod* mod, openrac_frame_fn fn, void* user) {
    (void)mod, (void)user;
    s_frame = fn;
    return 0;
}
/* OpenRAC moves a level's copy of some globals (the weapon table, the vendor's state: TABLE_MOVE
 * bytes, while s_table_moves) and pairs an address with the level's only near a global it knows:
 * their first 0x100 bytes move with them, a place further in does not (the port's guess keeps it). */
#define TABLE_MOVE 0x00020000u
static int s_table_moves;
/* The moby array's pointer (g_mobyTableBase, 0x1B1B5C; NTSC Greatest Hits' 0x80 before) moved by
 * the port too: an address relocated twice lands past it, where nothing is. */
#define ARRAY_MOVE 0x00030000u
static int s_array_moves;
static openrac_gaddr identity(openrac_gaddr a) {
    if (s_array_moves && (a - 0x001B1A00u < 0x200u || a - (0x001B1A00u + ARRAY_MOVE) < 0x200u)) {
        return a + ARRAY_MOVE;
    }
    if (s_table_moves && s_disc != NULL
        && (a - s_disc->weapon_table < 0x100u || a - s_disc->vendor < 0x100u)) {
        return a + TABLE_MOVE;
    }
    return a;
}
/* Where the game keeps the vendor's state now (its level's copy). */
static uint32_t vendor_root(void) {
    return s_disc->vendor + (s_table_moves ? TABLE_MOVE : 0u);
}
static int host_play_status(openrac_play_status* out) {
    *out = s_status;
    out->size = sizeof *out;
    return OPENRAC_HOOK_OK;
}
static int host_play_notice(openrac_mod* mod, const char* text) {
    (void)mod;
    snprintf(s_notice, sizeof s_notice, "%s", text != NULL ? text : "");
    return OPENRAC_HOOK_OK;
}
static int host_replaying(void) {
    return 0;
}
static int host_on_pad(openrac_mod* mod, openrac_pad_fn fn, void* user) {
    (void)mod, (void)user;
    s_pad = fn;
    return OPENRAC_HOOK_OK;
}
static int host_travel(openrac_mod* mod, int level) {
    (void)mod;
    if (s_travel_refused) {
        return OPENRAC_HOOK_UNKNOWN;
    }
    s_travelled = level;
    return OPENRAC_HOOK_OK;
}

/* The mod's save data, as the port keeps it with the game's save. */
static uint8_t s_save[2048];
static uint32_t s_save_size;
static uint32_t get32_of(const uint8_t* bytes) {
    uint32_t v;
    memcpy(&v, bytes, 4);
    return v;
}
static int host_save_set(openrac_mod* mod, const void* bytes, uint32_t size) {
    (void)mod;
    CHECK(size <= sizeof s_save);
    memcpy(s_save, bytes, size);
    s_save_size = size;
    return 0;
}
static uint32_t host_save_get(openrac_mod* mod, void* out, uint32_t size) {
    (void)mod;
    if (out != NULL) {
        memcpy(out, s_save, size < s_save_size ? size : s_save_size);
    }
    return s_save_size;
}
static int host_on_save(openrac_mod* mod, openrac_frame_fn fn, void* user) {
    (void)mod, (void)fn, (void)user;
    return 0;
}

static char s_published[64];
static char s_published_text[256];
static openrac_party_rules_fn s_rules_fn;
static int host_rules_publish(openrac_mod* mod, const void* data, uint32_t size, const char* text) {
    (void)mod;
    CHECK(size < sizeof s_published);
    memcpy(s_published, data, size);
    s_published[size] = 0;
    snprintf(s_published_text, sizeof s_published_text, "%s", text != NULL ? text : "");
    return OPENRAC_HOOK_OK;
}
static int host_on_rules(openrac_mod* mod, openrac_party_rules_fn fn, void* user) {
    (void)mod, (void)user;
    s_rules_fn = fn;
    return OPENRAC_HOOK_OK;
}

#ifdef OPENRAC_UI_LIST
/* The Item Log's page (OpenRAC 1.43): its callback, flags and Specials label, and what it shows. */
static openrac_ui_fn s_log_fn;
static int s_log_page = -1;
static uint32_t s_log_flags;
static char s_log_label[32];
static const openrac_ui_item* s_log_items;
static uint32_t s_log_count;
static int host_ui_page(openrac_mod* mod, uint32_t flags, openrac_ui_fn fn, void* user) {
    (void)mod, (void)user;
    s_log_fn = fn;
    s_log_flags = flags;
    return s_log_page = 0;
}
static int host_ui_specials(openrac_mod* mod, const char* label, int page) {
    (void)mod;
    snprintf(s_log_label, sizeof s_log_label, "%s", label);
    return page == s_log_page ? OPENRAC_HOOK_OK : OPENRAC_HOOK_UNKNOWN;
}
static int host_ui_set(openrac_mod* mod, int page, const openrac_ui_content* content) {
    (void)mod, (void)page;
    s_log_items = content->items;
    s_log_count = content->item_count;
    return OPENRAC_HOOK_OK;
}
/* The log's row for `place` (its name as the log shows it): its value, "" with no value, or NULL. */
static const char* log_row(const char* place) {
    const openrac_ui_event show = {sizeof show, OPENRAC_UI_SHOW, -1, 0, 0, 0};
    s_log_fn(NULL, s_log_page, &show);
    for (uint32_t k = 0; k < s_log_count; ++k) {
        if (strcmp(s_log_items[k].label, place) == 0) {
            return s_log_items[k].choice_count > 0 ? s_log_items[k].choices[0] : "";
        }
    }
    return NULL;
}
#endif

static openrac_api make_api(const char* version) {
    openrac_api api;
    memset(&api, 0, sizeof api);
    api.size = sizeof api;
    api.api_major = OPENRAC_MOD_API_MAJOR;
    api.api_minor = OPENRAC_MOD_API_MINOR;
    api.game = "rac2";
    api.version = version;
    api.openrac_version = "test";
    api.platform = "test";
    api.memory = s_memory;
    api.log = host_log;
    api.fail = host_fail;
    api.setting_bool = setting_bool;
    api.setting_int = setting_int;
    api.setting_float = setting_float;
    api.setting_string = setting_string;
    api.hook = host_hook;
    api.hook_entry = host_hook_entry;
    api.function = host_function;
    api.relocate_level_data = host_relocate_level;
    api.moby_slot_of = host_moby_slot_of;
    api.moby_list = host_moby_list;
    api.hero_pose = host_hero_pose;
    api.on_frame = host_on_frame;
    api.relocate_data = identity;
    api.play_status = host_play_status;
    api.play_notice = host_play_notice;
    api.party_replaying = host_replaying;
    api.on_pad = host_on_pad;
    api.play_travel = host_travel;
    api.save_data_set = host_save_set;
    api.save_data_get = host_save_get;
    api.on_save_data = host_on_save;
#ifdef OPENRAC_UI_LIST
    api.ui_page = host_ui_page;
    api.ui_specials_item = host_ui_specials;
    api.ui_set = host_ui_set;
#endif
    return api;
}

/* ---- helpers ---- */

static void tick(int level, uint32_t loads) {
    s_status.phase = OPENRAC_PLAY_PLAYING;
    s_status.level = level;
    s_status.loads = loads;
    s_frame(NULL);
}

static int location_of(int kind, int key) {
    for (size_t i = 0; i < r2_location_count; ++i) {
        if (r2_locations[i].kind == kind && r2_locations[i].key == key) {
            return (int)i;
        }
    }
    return -1;
}

static int give_place(int item) {
    const int i = location_of(R2K_GIVE, item);
    return i >= 0 ? i : location_of(R2K_DIRECT, item);
}

/* The place's bit at MARK_BITS: its order among the places kept there. */
static int mark_bit(int location) {
    int bit = 0;
    for (int i = 0; i < location; ++i) {
        const int k = r2_locations[i].kind;
        bit += k == R2K_GIVE || k == R2K_DIRECT || k == R2K_WRENCH;
    }
    return bit;
}

static int marked(int location) {
    return (get32(MARK_BITS) >> mark_bit(location)) & 1u;
}

static unsigned own_rac2(void) {
    static const char* const k[] = {"vanilla", "balanced", "non_broken", "unrestricted"};
    unsigned choice = 0;
    for (unsigned i = 0; i < 4; ++i) {
        choice = strcmp(s_start, k[i]) == 0 ? i : choice;
    }
    return (s_platinum ? R2O_PLATINUM : 0) | (s_platinum && s_platinum_progression ? R2O_PLATINUM_PROGRESSION : 0)
           | (s_megacorp ? R2O_MEGACORP : 0) | (s_gadgetron ? R2O_GADGETRON : 0)
           | (s_challenges ? R2O_CHALLENGES : 0) | (s_races ? R2O_RACES : 0) | (s_arenas ? R2O_ARENAS : 0) | (s_coords ? R2O_COORDS : 0)
           | (choice << R2O_START_SHIFT);
}

/* The placement the settings make, as the mod makes it. */
static void plan_of(r2_plan* plan) {
    const rando_options o = {s_seed, 1, 1, 0, 0, 0, 1, "standard", 0, 0, 0, 0, NULL};
    rando_settings s;
    rando_settings_of(&o, NULL, 0, &s);
    s.rac2_code = 1;
    s.rac2 = (uint16_t)own_rac2();
    s.pools &= (uint8_t)(POOL_GADGETS | POOL_WEAPONS);
    CHECK(r2_solve(&s, plan) == 0);
}

static int load_fresh(openrac_mod_load_fn load, openrac_mod* mod, openrac_api* api) {
    memset(s_memory, 0, MEMORY_SIZE);
    s_hook_count = 0;
    s_frame = NULL;
    s_pad = NULL;
    s_failed[0] = 0;
    s_notice[0] = 0;
    s_save_size = 0;
    return load(api, mod);
}

static int item_reward(const r2_plan* plan, int i) {
    return plan->reward[i].kind == R2R_ITEM ? plan->reward[i].value : -1;
}

/* ---- the checks ---- */

/* One disc: the give, the givers, Endako, the level starts, at its addresses. */
static void play_disc(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_hook_count == BASE_HOOKS
          && s_frame != NULL);
    if (s_frame == NULL || s_hook_count != BASE_HOOKS) {
        return;
    }
    for (int i = 0; i < s_hook_count; ++i) {
        CHECK(strncmp(s_hooks[i].name, "rac2.", 5) == 0);
    }
    r2_plan plan;
    plan_of(&plan);
    tick(1, 1);

    // The Dynamo's place gives its reward, once.
    const int dynamo = give_place(R2_DYNAMO);
    const int reward = item_reward(&plan, dynamo);
    CHECK(reward > 0);
    give(R2_DYNAMO);
    CHECK(s_memory[OWNED + (uint32_t)reward] == 1);
    CHECK(reward == R2_DYNAMO || s_memory[OWNED + R2_DYNAMO] == 0);
    CHECK(marked(dynamo));
    CHECK(strstr(s_notice, r2_item_name(reward)) != NULL);
    const int notice_duration = strcmp(disc->version, "pal") == 0 ? 150 : 180;
    for (int t = 0; t < notice_duration - 1; ++t) s_frame(NULL);
    CHECK(s_notice[0] != 0);
    s_frame(NULL);
    CHECK(s_notice[0] == 0);
    memset(s_memory + OWNED, 0, R2_ITEM_COUNT);
    give(R2_DYNAMO);
    CHECK(s_memory[OWNED + (uint32_t)reward] == 0);

    // A seller whose item the player has from elsewhere still sells: it is shown the place's state.
    const int tractor = give_place(R2_TRACTOR_BEAM);
    s_memory[OWNED + R2_TRACTOR_BEAM] = 1;
    s_giver_item = R2_TRACTOR_BEAM;
    ((void (*)(uint32_t))hook_named("rac2.moby.tractor_beam_seller.update"))(0x1000);
    CHECK(s_saw == 0);
    CHECK(marked(tractor));
    CHECK(s_memory[OWNED + R2_TRACTOR_BEAM] == 1);
    CHECK(s_memory[OWNED + (uint32_t)item_reward(&plan, tractor)] == 1);
    ((void (*)(uint32_t))hook_named("rac2.moby.tractor_beam_seller.update"))(0x1000);
    CHECK(s_saw == 1);

    // Todano's Sheepinator: its equip takes the place's reward, never a Sheepinator not owned.
    const int sheep = give_place(R2_SHEEPINATOR);
    CHECK(sheep >= 0 && plan.shuffled[sheep]);
    const int sheep_reward = item_reward(&plan, sheep);
    memset(s_memory + OWNED, 0, R2_ITEM_COUNT);
    s_equipped = -1;
    give(R2_SHEEPINATOR);
    if (sheep_reward > 0) {
        CHECK(equip(R2_SHEEPINATOR) == 1);
        CHECK(s_memory[OWNED + (uint32_t)sheep_reward] == 1);
        CHECK(s_equipped == sheep_reward);
    } else {
        // A reward that is no item (a boost, a part, an upgrade): nothing to hold.
        CHECK(equip(R2_SHEEPINATOR) == 0 && s_equipped == -1);
    }
    memset(s_memory + OWNED, 0, R2_ITEM_COUNT);
    s_equipped = -1;
    give(R2_SHEEPINATOR);
    CHECK(equip(R2_SHEEPINATOR) == 0 && s_equipped == -1);
    s_memory[OWNED + R2_SHEEPINATOR] = 1;
    CHECK(equip(R2_SHEEPINATOR) == 1 && s_equipped == R2_SHEEPINATOR);
    CHECK(equip(R2_CHOPPER) == 1 && s_equipped == R2_CHOPPER); /* the vendor's, not shuffled */

    // Endako's own sets: the Grindboots' place had, its byte the player's.
    const int grind = give_place(R2_GRINDBOOTS);
    const int grind_reward = item_reward(&plan, grind);
    memset(s_memory + OWNED, 0, R2_ITEM_COUNT);
    s_memory[OWNED + R2_GRINDBOOTS] = 1;
    tick(R2_ENDAKO, 2);
    CHECK(marked(grind));
    CHECK(s_memory[OWNED + (uint32_t)grind_reward] == 1);
    CHECK(grind_reward == R2_GRINDBOOTS || s_memory[OWNED + R2_GRINDBOOTS] == 0);

    // A level's start gives back what the places had gave.
    memset(s_memory + OWNED, 0, R2_ITEM_COUNT);
    tick(R2_OOZLA, 3);
    CHECK(s_memory[OWNED + (uint32_t)reward] == 1);
    CHECK(s_memory[OWNED + (uint32_t)item_reward(&plan, tractor)] == 1);
    CHECK(s_memory[OWNED + (uint32_t)grind_reward] == 1);

    // The Ship Shack's buttons: held L1+R1+L2+R2, Start pressed, the trip; the Start not passed on.
    uint8_t pad[20];
    memset(pad, 0xFF, sizeof pad);
    CHECK(s_pad != NULL);
    const uint16_t held = 1024 | 2048 | 256 | 512;
    pad[0] = (uint8_t)~held;
    pad[1] = (uint8_t)(~held >> 8);
    s_pad(NULL, 0, pad, (int)sizeof pad);
    const uint16_t all = held | 8;
    pad[0] = (uint8_t)~all;
    pad[1] = (uint8_t)(~all >> 8);
    s_travelled = -1;
    s_pad(NULL, 0, pad, (int)sizeof pad);
    CHECK((pad[0] & 8) != 0); /* Start released for the game */
    tick(R2_OOZLA, 3);
    CHECK(s_travelled == R2_SHIP_SHACK);
    // Not in the Ship Shack itself.
    s_travelled = -1;
    s_status.level = R2_SHIP_SHACK;
    memset(pad, 0xFF, sizeof pad);
    s_pad(NULL, 0, pad, (int)sizeof pad);
    pad[0] = (uint8_t)~held;
    pad[1] = (uint8_t)(~held >> 8);
    s_pad(NULL, 0, pad, (int)sizeof pad);
    pad[0] = (uint8_t)~all;
    pad[1] = (uint8_t)(~all >> 8);
    s_pad(NULL, 0, pad, (int)sizeof pad);
    tick(R2_SHIP_SHACK, 4);
    CHECK(s_travelled == -1);

    // A party: the host's game publishes its seed's code and the words.
    openrac_api party = make_api(disc->version);
    party.party_rules_publish = host_rules_publish;
    party.on_party_rules = host_on_rules;
    s_rules_fn = NULL;
    s_published[0] = 0;
    s_seed = "party-host";
    CHECK(load_fresh(load, mod, &party) == 0 && s_rules_fn != NULL && s_published[0] == 'C');
    CHECK(strstr(s_published_text, "Logic: standard") != NULL);
    char host_code[64];
    snprintf(host_code, sizeof host_code, "%s", s_published);
    s_seed = "party-member";
    CHECK(load_fresh(load, mod, &party) == 0 && s_hook_count == BASE_HOOKS
          && strcmp(s_published, host_code) != 0);
    rando_settings host;
    CHECK(rando_decode(host_code, &host) && host.rac2_code);
    r2_plan host_plan;
    CHECK(r2_solve(&host, &host_plan) == 0);
    s_rules_fn(NULL, host_code, (uint32_t)strlen(host_code));
    tick(1, 5);
    memset(s_memory + OWNED, 0, R2_ITEM_COUNT);
    set32(MARK_BITS, 0);
    give(R2_DYNAMO);
    CHECK(s_memory[OWNED + (uint32_t)item_reward(&host_plan, dynamo)] == 1);
    s_rules_fn(NULL, NULL, 0);
    s_rules_fn(NULL, "not a code", 10);
    s_seed = "going commando";

    // A code from before 2.7 (no C prefix) is refused, with what to do.
    s_seed = "0000-0000-0000";
    rando_settings old = {0};
    old.seed = 12345;
    old.keep_start = 1;
    old.pools = POOL_GADGETS;
    char old_code[RANDO_CODE_SIZE];
    rando_encode(&old, old_code);
    s_seed = old_code;
    CHECK(load_fresh(load, mod, &api) != 0 && strstr(s_failed, "start with C") != NULL);
    s_seed = "going commando";
}

/* Platinum bolts, the vendors' slots, the challenges and the starting weapons. */
static void new_places(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    s_platinum = s_megacorp = s_challenges = s_races = s_arenas = 1;
    s_start = "unrestricted";
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0);
    CHECK(hook_named("rac2.collectibles.platinum_count") != NULL);
    CHECK(hook_named("rac2.vendor.build_list") != NULL && hook_named("rac2.vendor.price") != NULL);
    if (s_frame == NULL || hook_named("rac2.vendor.build_list") == NULL) {
        s_platinum = s_megacorp = s_challenges = s_races = s_arenas = 0;
        s_start = "vanilla";
        return;
    }
    r2_plan plan;
    plan_of(&plan);

    // A new game's first tick: the two starting weapons, the tutorial's not started with gone.
    s_memory[OWNED + R2_LANCER] = 1;
    s_memory[OWNED + R2_GRAVITY_BOMB] = 1;
    tick(R2_ARANOS, 1);
    CHECK(s_memory[OWNED + plan.start[0]] == 1 && s_memory[OWNED + plan.start[1]] == 1);
    for (int k = 0; k < 2; ++k) {
        const int t = k == 0 ? R2_LANCER : R2_GRAVITY_BOMB;
        if (plan.start[0] != t && plan.start[1] != t) {
            CHECK(s_memory[OWNED + (uint32_t)t] == 0);
        }
    }
    // A pack had mid-level: Clank on his back at once, not at the next load.
    s_memory[disc->clank_off] = 1;
    s_memory[OWNED + R2_HELI_PACK] = 1;
    tick(R2_ARANOS, 1);
    CHECK(s_memory[disc->clank_off] == 0);
    s_memory[OWNED + R2_HELI_PACK] = 0;

    // The tutorial giving its Lancer again gives nothing, on Aranos or after it; one the game's
    // own bytes set is taken back at the next tick.
    if (plan.start[0] != R2_LANCER && plan.start[1] != R2_LANCER) {
        // The game's equip of it (with its gives, at the Ship Shack's load): refused.
        s_equipped = -1;
        CHECK(equip(R2_LANCER) == 0 && s_equipped == -1);
        // In the quick select and in his hand (a save keeps it there): taken out, the wrench in his
        // hand at once, a level loading too, and no switch request asked of the game.
        set32(disc->equipped + 0x20u + 8u, R2_LANCER);
        set32(disc->equipped, R2_LANCER);
        s_status.phase = OPENRAC_PLAY_LOADING;
        s_status.level = R2_OOZLA;
        s_frame(NULL);
        CHECK(get32(disc->equipped) == 10);
        CHECK(get32(disc->equipped + 0x20u + 8u) == 0);
        CHECK(s_equipped == -1);
        tick(R2_SHIP_SHACK, 7);
        set32(disc->equipped, 0);
        give(R2_LANCER);
        CHECK(s_memory[OWNED + R2_LANCER] == 0);
        tick(R2_SHIP_SHACK, 2);
        give(R2_LANCER);
        CHECK(s_memory[OWNED + R2_LANCER] == 0);
        s_memory[OWNED + R2_LANCER] = 1;
        tick(R2_SHIP_SHACK, 2);
        CHECK(s_memory[OWNED + R2_LANCER] == 0);
        tick(R2_ARANOS, 3);
    }

    // Platinum bolts: the count is the platinum bolts had as rewards, never the game's.
    int32_t (*count)(void) = (int32_t (*)(void))hook_named("rac2.collectibles.platinum_count");
    CHECK(count() == 0);
    int pb_item = -1, pb_platinum = -1;
    for (size_t i = 0; i < r2_location_count; ++i) {
        if (r2_locations[i].kind != R2K_PLATINUM) {
            continue;
        }
        if (pb_item < 0 && plan.reward[i].kind == R2R_ITEM && !s_memory[OWNED + plan.reward[i].value]) {
            pb_item = (int)i;
        }
        if (pb_platinum < 0 && plan.reward[i].kind == R2R_PLATINUM) {
            pb_platinum = (int)i;
        }
    }
    CHECK(pb_item >= 0 && pb_platinum >= 0);
    if (pb_item >= 0 && pb_platinum >= 0) {
        // A bolt in the table before a load is the save's: no reward.
        tick(R2_OOZLA, 2);
        s_memory[disc->platinum + r2_locations[pb_item].key] = 1;
        tick(R2_OOZLA, 2);
        CHECK(s_memory[OWNED + plan.reward[pb_item].value] == 1);
        CHECK(strstr(s_notice, r2_item_name(plan.reward[pb_item].value)) != NULL);
        CHECK(count() == 0);
        s_memory[disc->platinum + r2_locations[pb_platinum].key] = 1;
        tick(R2_OOZLA, 2);
        CHECK(count() == 1);
    }

    // An extra challenge won: its reward, once.
    int ch = -1;
    for (size_t i = 0; i < r2_location_count && ch < 0; ++i) {
        if (r2_locations[i].kind == R2K_CHALLENGE && plan.reward[i].kind == R2R_BOLTS) {
            ch = (int)i;
        }
    }
    if (ch >= 0) {
        const int key = r2_locations[ch].key;
        set32(disc->bolts, 100000);
        s_memory[disc->challenges + (uint32_t)(key / 3) * 5u + (uint32_t)(key % 3) + 1u] = 1;
        tick(R2_OOZLA, 2);
        CHECK(get32(disc->bolts) == 120000);
        tick(R2_OOZLA, 2);
        CHECK(get32(disc->bolts) == 120000);
#ifdef OPENRAC_UI_LIST
        // In the Item Log, the last had first, by its number on its planet ("Feltzin: Challenge 2"; its
        // story fight is the first).
        char named[64];
        const char* colon = strchr(r2_locations[ch].name, ':');
        snprintf(named, sizeof named, "%.*s: Challenge %d", (int)(colon - r2_locations[ch].name),
                 r2_locations[ch].name, key % 3 + 2);
        CHECK(log_row(named) != NULL && log_row(r2_locations[ch].name) == NULL);
        CHECK(s_log_count > 0 && strcmp(s_log_items[0].label, named) == 0);
#endif
    }

    // Extra hoverbike races: each of the 8 shuffled; one won (its course's win count, Barlow's from
    // the story's +0x4D, Joba's from +0x57) gives its reward, once.
    int races = 0, rc = -1;
    for (size_t i = 0; i < r2_location_count; ++i) {
        if (r2_locations[i].kind == R2K_RACE) {
            ++races;
            CHECK(plan.shuffled[i]);
            if (rc < 0 && plan.reward[i].kind == R2R_BOLTS) {
                rc = (int)i;
            }
        }
    }
    CHECK(races == 8);
    if (rc >= 0) {
        const int key = r2_locations[rc].key;
        set32(disc->bolts, 100000);
        s_memory[disc->progress + (key < 4 ? 0x4Du : 0x57u) + (uint32_t)(key % 4) + 1u] = 1;
        tick(R2_OOZLA, 2);
        CHECK(get32(disc->bolts) == 120000);
        tick(R2_OOZLA, 2);
        CHECK(get32(disc->bolts) == 120000);
#ifdef OPENRAC_UI_LIST
        CHECK(s_log_count > 0 && strcmp(s_log_items[0].label, r2_locations[rc].name) == 0);
#endif
    }

    // Extra arena challenges: the 20 shuffled; one won (its win count, a byte of the story's) gives its
    // reward, once.
    int arenas = 0, ac = -1;
    for (size_t i = 0; i < r2_location_count; ++i) {
        if (r2_locations[i].kind == R2K_ARENA) {
            ++arenas;
            CHECK(plan.shuffled[i]);
            if (ac < 0 && plan.reward[i].kind == R2R_BOLTS) {
                ac = (int)i;
            }
        }
    }
    CHECK(arenas == 20);
    if (ac >= 0) {
        set32(disc->bolts, 100000);
        s_memory[disc->progress + r2_locations[ac].key] = 1;
        tick(R2_OOZLA, 2);
        CHECK(get32(disc->bolts) == 120000);
        tick(R2_OOZLA, 2);
        CHECK(get32(disc->bolts) == 120000);
    }

    // The Megacorp vendor on Endako: its slots not bought, each with the slot weapon's own model.
    void (*build)(int32_t) = (void (*)(int32_t))hook_named("rac2.vendor.build_list");
    int32_t (*price)(void) = (int32_t (*)(void))hook_named("rac2.vendor.price");
    // In the level's copy of the vendor's state, as OpenRAC has it: its list and length are more
    // than 0x100 bytes in, so the mod relocates the state's start, then adds them.
    s_table_moves = 1;
    const uint32_t root = vendor_root();
    tick(R2_ENDAKO, 2); /* on Endako (the same load: nothing of a level's start) */
    // Each Megacorp weapon's record, with its model (0x100 plus the item, at +0x14).
    for (size_t k = 0; k < sizeof k_megacorp / sizeof k_megacorp[0]; ++k) {
        const int item = k_megacorp[k].item;
        s_memory[disc->subid + (uint32_t)item] = (uint8_t)item;
        set32(disc->weapon_table + TABLE_MOVE + (uint32_t)item * 0xE0u + 0x14u, 0x100u + (uint32_t)item);
    }
    for (int level = 0; level < 32; ++level) {
        s_memory[disc->map + (uint32_t)level] = level == R2_ARANOS || level == R2_ENDAKO;
    }
    set32(disc->screen, 5);
    memset(s_memory + OWNED + R2_CHOPPER, 0, 1);
    s_memory[OWNED + R2_CHOPPER] = 1; /* the player has a Chopper from elsewhere: its slot still sells */
    // The game sells Oozla's weapons on Endako (a later planet), but Oozla is not on the ship's map:
    // only Endako's slots, then the ammunition.
    s_memory[disc->map + R2_OOZLA] = 0;
    build(0);
    CHECK((int)get32(root + 0x740u) == 3);
    for (int k = 0; k < 2; ++k) {
        int32_t e[6];
        memcpy(e, s_memory + root + 0x140u + (uint32_t)k * 0x18u, sizeof e);
        CHECK(e[0] == R2_PULSE_RIFLE || e[0] == R2_MINITURRET_GLOVE);
    }
    // With Oozla's coordinates: its slots too.
    s_memory[disc->map + R2_OOZLA] = 1;
    build(0);
    const int listed = (int)get32(root + 0x740u);
    /* Chopper, Blitz Gun, Pulse Rifle, Miniturret Glove (Endako's and Oozla's), then the ammunition
     * in the same list, as the game's own vendor has it. */
    CHECK(listed == 5);
    for (int k = 0; k < listed; ++k) {
        int32_t e[6];
        memcpy(e, s_memory + root + 0x140u + (uint32_t)k * 0x18u, sizeof e);
        CHECK(e[1] == (k == listed - 1 ? 1 : 0));
        CHECK(k == listed - 1 || location_of(R2K_MEGACORP, e[0]) >= 0);
        CHECK(k == listed - 1 || e[2] == 0x100 + e[0]); /* the slot weapon's own model */
    }
    // A later planet's coordinates had: its slots on this planet's vendor too, though the game sells
    // them only from that planet on (Barlow's Seeker Gun, on Endako).
    s_memory[disc->map + R2_BARLOW] = 1;
    build(0);
    CHECK((int)get32(root + 0x740u) == listed + 1);
    s_memory[disc->map + R2_BARLOW] = 0;
    build(0);
    CHECK((int)get32(root + 0x740u) == listed);
    // The vendor on screen when Barlow opens: listed again at once, by the next tick.
    s_memory[disc->map + R2_BARLOW] = 1;
    tick(R2_ENDAKO, 2);
    CHECK((int)get32(root + 0x740u) == listed + 1);
    s_memory[disc->map + R2_BARLOW] = 0;
    tick(R2_ENDAKO, 2);
    CHECK((int)get32(root + 0x740u) == listed);
    // Its price is the slot weapon's own.
    set32(root + 0x80u, 0);
    s_memory[disc->subid + R2_CHOPPER] = 99;
    int32_t first[6];
    memcpy(first, s_memory + root + 0x140u, sizeof first);
    CHECK(price() == 1000 + first[0]);
    // Buying it gives the slot's reward, and the slot is gone from the list.
    const int slot = location_of(R2K_MEGACORP, first[0]);
    const r2_reward sr = plan.reward[slot];
    give(first[0]);
    if (sr.kind == R2R_ITEM) {
        CHECK(s_memory[OWNED + sr.value] == 1);
    }
    // The vendor's equip after the purchase puts nothing in his hand.
    s_equipped = -1;
    CHECK(equip(first[0]) == 0 && s_equipped == -1);
    if (sr.kind == R2R_ITEM) {
        CHECK(equip(sr.value) == 0 && s_equipped == -1);
    }
    build(0);
    CHECK((int)get32(root + 0x740u) == listed - 1);
    // The ammunition's price is the game's own (an ammunition row is not a slot).
    set32(root + 0x80u, (uint32_t)(listed - 2));
    int32_t e[6];
    memcpy(e, s_memory + root + 0x140u + (uint32_t)(listed - 2) * 0x18u, sizeof e);
    CHECK(e[1] == 1 && price() == 1000 + s_memory[disc->subid + (uint32_t)e[0]]);
    set32(disc->screen, 0);
    // The slot bought is kept in the mod's save data, with the seed's tag.
    CHECK(s_save_size >= 16 && get32_of(s_save) == 0x52325633u); /* the order may be after */
    s_table_moves = 0;

    s_platinum = s_megacorp = s_challenges = s_races = s_arenas = 0;
    s_start = "vanilla";
}

/* The game tweaks, on a game of this seed. */
static openrac_play_query_fn s_query;
static void* s_query_user;

static int host_on_play_query(openrac_mod* mod, uint32_t kinds, openrac_play_query_fn fn, void* user) {
    (void)mod;
    CHECK((kinds & (OPENRAC_PLAY_QUERY_REVISIT_BOLTS | OPENRAC_PLAY_QUERY_REVISIT_XP))
          == (OPENRAC_PLAY_QUERY_REVISIT_BOLTS | OPENRAC_PLAY_QUERY_REVISIT_XP));
    s_query = fn;
    s_query_user = user;
    return OPENRAC_HOOK_OK;
}

/* What a revisited level's enemy gets: the game's revisit reward, the first visit's beside it. */
static int32_t revisit(uint32_t kind, int32_t again, int32_t first) {
    openrac_play_query q = {sizeof q, kind, R2_BARLOW, 0, 0, again, first, again};

    if (s_query != NULL) {
        s_query(s_query_user, &q);
    }
    return q.value;
}

static void tweaks(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    s_wupash = s_multiplier = s_kills = s_extend = s_revisit = s_arena_xp = 1;
    s_query = NULL;
    s_weapon_xp = 200;
    s_nanotech_xp = 50;
    s_table_moves = 1;
    openrac_api api = make_api(disc->version);
    api.on_play_query = host_on_play_query;
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0);
    CHECK(hook_named("rac2.combat.count_kill") != NULL && hook_named("rac2.weapon.level_up") != NULL);
    if (s_frame != NULL && hook_named("rac2.combat.count_kill") != NULL) {
        tick(R2_OOZLA, 1);
        CHECK(s_memory[disc->wupash] == 1);
        // Remove Revisit Rewards Change: the first visit's; an enemy only there on revisits, its own.
        CHECK(s_query != NULL);
        CHECK(revisit(OPENRAC_PLAY_QUERY_REVISIT_BOLTS, 163, 54) == 54
              && revisit(OPENRAC_PLAY_QUERY_REVISIT_XP, 209, 143) == 143);
        CHECK(revisit(OPENRAC_PLAY_QUERY_REVISIT_BOLTS, 36, 0) == 36
              && revisit(OPENRAC_PLAY_QUERY_REVISIT_XP, 47, 0) == 47);
        CHECK(s_memory[disc->kill_scale] == 100 && s_memory[disc->kill_scale + 31] == 100);
        // Remove Arena Rewards Degradation: the arenas' experience caps (20 shorts after them), none a
        // challenge's kills pass.
        for (uint32_t i = 0; i < 20; ++i) {
            CHECK(s_memory[disc->kill_scale + 32u + 2u * i] == 0xFF
                  && s_memory[disc->kill_scale + 33u + 2u * i] == 0x7F);
        }
        // Their base, the planet's other enemies' experience; the short after (an arena kill's bolts)
        // is left alone.
        for (uint32_t i = 0; i < 20; ++i) {
            const int want = i < 10 ? 143 : i == 19 ? 0 : i == 14 || i >= 17 ? 172 : 386;
            CHECK(s_memory[disc->kill_scale + 72u + 2u * i] + 256 * s_memory[disc->kill_scale + 73u + 2u * i] == want);
        }
        // The kill scale tables' own place (the executable's 100, 50, 40, ...), not APRac2's disc
        // offset made a RAM address (0x001A8858 on NTSC-U, 0x001A8908 on PAL: text).
        CHECK(disc->kill_scale == (strcmp(disc->version, "pal") == 0 ? 0x001A8728u : 0x001A8678u));
        // The Lancer's first record (30) needs half its experience at 200%, in the level's table
        // (where OpenRAC moved it), its next record the extension's; the nanotech table below it
        // needs twice its experience at 50%.
        const uint32_t table = disc->weapon_table + TABLE_MOVE;
        uint16_t xp, nano;
        memcpy(&xp, s_memory + table + 30u * 0xE0u + 0x6Cu, 2);
        CHECK(xp == 280 / 2);
        CHECK(s_memory[table + 22u * 0xE0u + 0x4Au] == 65);
        memcpy(&nano, s_memory + table - 0x310u + 4u, 2);
        CHECK(nano == 180 * 2);
        memcpy(&nano, s_memory + disc->weapon_table + 30u * 0xE0u + 0x6Cu, 2);
        CHECK(nano == 0); // nothing written where the table was not
        // The bolt multiplier shows on while a kill counts, and is the game's after.
        s_memory[disc->multiplier] = 0;
        ((void (*)(uint32_t, int32_t))hook_named("rac2.combat.count_kill"))(0x1000, 3);
        CHECK(s_kill_multiplier == 1 && s_memory[disc->multiplier] == 0);
        // The Thruster-Pack without the Heli-Pack: the hero's update sees the Heli-Pack owned (his
        // state machine hovers only then), and it is not owned after.
        void (*hero)(void) = (void (*)(void))hook_named("rac2.player.update");
        CHECK(hero != NULL);
        if (hero != NULL) {
            s_memory[OWNED + R2_THRUSTER_PACK] = 1;
            s_memory[OWNED + R2_HELI_PACK] = 0;
            // Clank wearing the Heli-Pack (the menu's choice, the slot's, and the Hydro-Pack's to give
            // back): the Thruster-Pack instead, swapped as the game swaps it.
            const uint32_t hero_state = disc->clank_off - 0x24FCu, choice = disc->equipped + 12u;
            s_memory[disc->clank_off] = 0;
            set32(choice, 2);
            set32(hero_state + 0x1334u, 2);
            set32(hero_state + 0x1338u, 2);
            set32(hero_state + 0x22F0u, 2);
            set32(hero_state + 0x230Cu, 2);
            set32(hero_state + 0x22D4u, 0);
            s_memory[disc->multiplier - 1u] = 0;
            hero();
            CHECK(s_heli_seen == 1 && s_memory[OWNED + R2_HELI_PACK] == 0);
            CHECK(get32(choice) == 3 && get32(hero_state + 0x22D4u) == 3 && get32(hero_state + 0x230Cu) == 3
                  && s_memory[disc->multiplier - 1u] == 1);
            // The slot made with the Heli-Pack at a level's start, no pack chosen (current 0).
            set32(hero_state + 0x22F0u, 0);
            set32(hero_state + 0x22D4u, 0);
            hero();
            CHECK(get32(hero_state + 0x22D4u) == 3 && get32(hero_state + 0x22F0u) == 0);
            // The game took the request and dropped its swap: asked again, the pack worn current.
            set32(hero_state + 0x22F0u, 3);
            set32(hero_state + 0x22D4u, 0);
            hero();
            CHECK(get32(hero_state + 0x22D4u) == 3 && get32(hero_state + 0x22F0u) == 2);
            // While the slot swaps, and with the Thruster-Pack worn, nothing is asked.
            set32(hero_state + 0x22F0u, 3);
            set32(hero_state + 0x22D4u, 0);
            set32(hero_state + 0x1334u, 3);
            hero();
            CHECK(get32(hero_state + 0x22D4u) == 0 && get32(hero_state + 0x22F0u) == 3);
            set32(hero_state + 0x1334u, 2);
            set32(hero_state + 0x1338u, 3);
            hero();
            CHECK(get32(hero_state + 0x22D4u) == 0 && get32(hero_state + 0x22F0u) == 3);
            set32(hero_state + 0x1338u, 2);
            set32(hero_state + 0x22F0u, 2);
            // The Heli-Pack had too: Clank's pack the player's choice.
            s_memory[OWNED + R2_HELI_PACK] = 1;
            set32(choice, 2);
            set32(hero_state + 0x22D4u, 0);
            hero();
            CHECK(get32(choice) == 2 && get32(hero_state + 0x22D4u) == 0);
            s_memory[OWNED + R2_HELI_PACK] = 0;
            set32(choice, 0);
            set32(hero_state + 0x1334u, 0);
            set32(hero_state + 0x1338u, 0);
            set32(hero_state + 0x22F0u, 0);
            set32(hero_state + 0x230Cu, 0);
            set32(hero_state + 0x22D4u, 0);
            s_memory[disc->multiplier - 1u] = 0;
            s_memory[OWNED + R2_THRUSTER_PACK] = 0; /* neither: nothing shown */
            hero();
            CHECK(s_heli_seen == 0 && s_memory[OWNED + R2_HELI_PACK] == 0);
        }
        // Extended progression: a weapon with its record's experience levels up.
        s_memory[OWNED + R2_LANCER] = 1;
        s_memory[disc->subid + R2_LANCER] = 30;
        set32(disc->weapon_xp + R2_LANCER * 4u, 0x7FFFFFF0u);
        s_message_item = s_message_text = -1;
        tick(R2_OOZLA, 1);
        CHECK(s_memory[disc->subid + R2_LANCER] > 30);
        // Its upgrade shows the game's message, as the game's own level-ups do.
        CHECK(s_message_item == R2_LANCER && s_message_text == -1);
        // A RaC1 weapon's third version: its own text, 0x268C plus the record (APRac2's).
        s_memory[OWNED + 12] = 1;
        s_memory[disc->subid + 12] = 0x73 - 1;
        s_memory[table + (0x73u - 1u) * 0xE0u + 0x6Cu] = 1;
        s_memory[table + (0x73u - 1u) * 0xE0u + 0x4Au] = 0x73;
        set32(disc->weapon_xp + 12u * 4u, 0x7FFFFFF0u);
        tick(R2_OOZLA, 1);
        CHECK(s_memory[disc->subid + 12] >= 0x73);
        CHECK(s_message_item == 12 && (s_memory[disc->subid + 12] != 0x73 || s_message_text == 0x268C + 0x73));
        // The weapon held: its level-up the game's (its collection update plays the upgrade
        // animation, then levels up), not the mod's; its version flagged as challenge mode's shows
        // the game 0 while its update runs, its own after. Not held, the mod's again.
        void (*progress)(void) = (void (*)(void))hook_named("rac2.hero.update_collection_progress");
        CHECK(progress != NULL);
        if (progress != NULL) {
            const uint32_t flag = table + 40u * 0xE0u + 0x04u;
            s_memory[disc->subid + R2_LANCER] = 40;
            set32(table + 40u * 0xE0u + 0x6Cu, 1);
            s_memory[table + 40u * 0xE0u + 0x4Au] = 41;
            s_memory[flag] = 1;
            set32(disc->equipped, R2_LANCER);
            tick(R2_OOZLA, 1);
            CHECK(s_memory[disc->subid + R2_LANCER] == 40);
            s_flag_watched = flag;
            progress();
            CHECK(s_flag_seen == 0 && s_memory[flag] == 1);
            s_memory[flag] = 3; /* a flag the game never levels from: the mod's */
            progress();
            CHECK(s_flag_seen == 3);
            tick(R2_OOZLA, 1);
            CHECK(s_memory[disc->subid + R2_LANCER] > 40);
            s_memory[disc->subid + R2_LANCER] = 40;
            s_memory[flag] = 1;
            set32(disc->equipped, 0);
            progress();
            CHECK(s_flag_seen == 1);
            tick(R2_OOZLA, 1);
            CHECK(s_memory[disc->subid + R2_LANCER] > 40);
            // A RaC1 weapon's third version the game's level-up got, held: its own text.
            set32(disc->equipped, 12);
            s_memory[disc->subid + 12] = 0x72;
            s_memory[table + 0x72u * 0xE0u + 0x4Au] = 0;
            tick(R2_OOZLA, 1);
            s_message_text = -1;
            s_memory[disc->subid + 12] = 0x73;
            tick(R2_OOZLA, 1);
            CHECK(s_message_text == 0x268C + 0x73);
            set32(disc->equipped, 0);
            s_flag_watched = 0;
        }
        // The experience bar: red while the version has experience to reach, blue at its last.
        void (*colors)(int32_t, uint32_t, uint32_t, uint32_t) =
            (void (*)(int32_t, uint32_t, uint32_t, uint32_t))hook_named("rac2.item.colors");
        CHECK(colors != NULL);
        if (colors != NULL) {
            const uint32_t first = 0x00100000u, second = 0x00100004u;
            s_memory[disc->subid + R2_CHOPPER] = 22;
            set32(table + 22u * 0xE0u, 1);
            colors(R2_CHOPPER, first, second, 0x00100008u);
            CHECK(get32(first) == 0x6049C1FFu && get32(second) == 0x60001EFFu);
            set32(table + 22u * 0xE0u + 0x6Cu, 0);
            colors(R2_CHOPPER, first, second, 0x00100008u);
            CHECK(get32(first) == 0x55F0C070u && get32(second) == 0x55F0C070u);
        }
    }
    s_table_moves = 0;
    s_wupash = s_multiplier = s_kills = s_extend = s_revisit = s_arena_xp = 0;
    s_weapon_xp = s_nanotech_xp = 100;
}

/* Raritanium Multiplier: each Raritanium the game adds counts that many times; spending, a load and
 * the setting at 1 are left as the game has them. */
static void raritanium(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    // The counter next to the bolts, on each disc.
    CHECK(disc->raritanium == disc->bolts + 4u);

    // Off (1, the default): a pickup is 1.
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0);
    set32(disc->raritanium, 5);
    tick(R2_OOZLA, 1);
    set32(disc->raritanium, 6);
    tick(R2_OOZLA, 1);
    CHECK(get32(disc->raritanium) == 6);

    s_raritanium = 10;
    api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0);
    set32(disc->raritanium, 5);
    tick(R2_OOZLA, 1);
    CHECK(get32(disc->raritanium) == 5); // the first tick only reads it
    set32(disc->raritanium, 6);          // 1 picked up: 10
    tick(R2_OOZLA, 1);
    CHECK(get32(disc->raritanium) == 15);
    tick(R2_OOZLA, 1);
    CHECK(get32(disc->raritanium) == 15);
    set32(disc->raritanium, 18);         // 3 at once: 30
    tick(R2_OOZLA, 1);
    CHECK(get32(disc->raritanium) == 45);
    set32(disc->raritanium, 5);          // spent at a vendor: as it is
    tick(R2_OOZLA, 1);
    CHECK(get32(disc->raritanium) == 5);
    set32(disc->raritanium, 100);        // a save loaded (the loads count moves): as it is
    tick(R2_OOZLA, 2);
    CHECK(get32(disc->raritanium) == 100);
    set32(disc->raritanium, 0x7FFFFFF0u); // no overflow (another load: read as it is)
    tick(R2_OOZLA, 3);
    CHECK(get32(disc->raritanium) == 0x7FFFFFF0u);
    set32(disc->raritanium, 0x7FFFFFF2u);
    tick(R2_OOZLA, 3);
    CHECK(get32(disc->raritanium) == 0x7FFFFFFFu);

    // Past the slider's end: 30.
    s_raritanium = 99;
    api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0);
    set32(disc->raritanium, 0);
    tick(R2_OOZLA, 1);
    set32(disc->raritanium, 1);
    tick(R2_OOZLA, 1);
    CHECK(get32(disc->raritanium) == 30);
    set32(disc->raritanium, 0);
    s_raritanium = 1;
}

/* Start at the Ship Shack: the tutorial is skipped, and a game that leaves it anyway is sent on. */
static void shack_start(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    openrac_api api = make_api(disc->version);

    // Off: Aranos plays as the game does.
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && hook_named("rac2.planet.unlock") == NULL);
    s_travelled = -1;
    tick(R2_ARANOS, 1);
    CHECK(s_travelled == -1);

    // On, the vanilla weapons: the game on Aranos gets the Lancer and the Gravity Bomb, Oozla on the
    // ship's map, and the trip, once.
    s_shack_start = 1;
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && hook_named("rac2.planet.unlock") != NULL);
    if (s_frame == NULL || hook_named("rac2.planet.unlock") == NULL) {
        s_shack_start = 0;
        return;
    }
    s_travelled = s_unlocked = -1;
    tick(R2_ARANOS, 1);
    CHECK(s_travelled == R2_SHIP_SHACK && s_unlocked == R2_OOZLA);
    CHECK(s_memory[OWNED + R2_LANCER] == 1 && s_memory[OWNED + R2_GRAVITY_BOMB] == 1);
    s_travelled = -1;
    tick(R2_ARANOS, 1);
    CHECK(s_travelled == -1);
    tick(R2_SHIP_SHACK, 2);
    tick(R2_OOZLA, 3);
    CHECK(s_travelled == -1);

    // The travel refused: the tutorial played, its end goes to Oozla, and from there the Ship Shack.
    s_travel_refused = 1;
    tick(R2_ARANOS, 4);
    s_travel_refused = 0;
    tick(R2_OOZLA, 5);
    CHECK(s_travelled == R2_SHIP_SHACK);
    s_travelled = -1;
    tick(R2_OOZLA, 6);
    CHECK(s_travelled == -1);

    // The seed's starting weapons.
    s_start = "balanced";
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0);
    r2_plan plan;
    plan_of(&plan);
    s_travelled = -1;
    tick(R2_ARANOS, 1);
    CHECK(s_travelled == R2_SHIP_SHACK);
    CHECK(s_memory[OWNED + (uint32_t)plan.start[0]] == 1 && s_memory[OWNED + (uint32_t)plan.start[1]] == 1);
    s_start = "vanilla";

    // An OpenRAC without the hook point: the setting is off, the rest loads.
    s_unlock_missing = 1;
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
    s_travelled = -1;
    tick(R2_ARANOS, 1);
    CHECK(s_travelled == -1);
    s_unlock_missing = 0;
    s_shack_start = 0;
}

/* Shuffle coordinates: the start's planets at the Ship Shack, a giver's place had, a level's own
 * load passing only for a planet the player has. */
static void coordinates(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    s_coords = 1;
    openrac_api api = make_api(disc->version);

    // An OpenRAC without the hook point: the mod says what it needs.
    s_unlock_missing = 1;
    CHECK(load_fresh(load, mod, &api) != 0 && strstr(s_failed, "rac2.planet.unlock") != NULL);
    s_unlock_missing = 0;
    // First an OpenRAC without the reward trigger's hook point: the level's bytes held off.
    s_trigger_missing = 1;

    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && hook_named("rac2.planet.unlock") != NULL);
    void (*unlock)(int32_t) = (void (*)(int32_t))hook_named("rac2.planet.unlock");
    if (s_frame == NULL || unlock == NULL) {
        s_coords = 0;
        return;
    }
    r2_plan plan;
    plan_of(&plan);

    // A new game: the start's coordinates on the map, and the trip to the Ship Shack, though
    // "Start at the Ship Shack" is off.
    s_map = 0;
    s_travelled = -1;
    tick(R2_ARANOS, 1);
    CHECK(s_travelled == R2_SHIP_SHACK && s_map == plan.start_planets);

    // Oozla's store scene gives Maktar's coordinates in the game: that place's reward instead.
    const int store = location_of(R2K_COORD, 2);
    CHECK(store >= 0 && plan.shuffled[store]);
    // The scene deletes itself, unplayed, when Maktar is on the map already (a starting planet):
    // on Oozla, the place not had, Maktar's byte of the map is off; elsewhere it is the player's.
    const uint32_t maktar = disc->map + 2u;
    const uint8_t start_maktar = (uint8_t)((plan.start_planets >> 2) & 1u);
    s_memory[maktar] = 1;
    tick(R2_OOZLA, 2);
    CHECK(s_memory[maktar] == 0);
    tick(R2_SHIP_SHACK, 3);
    CHECK(s_memory[maktar] == start_maktar);
    s_memory[maktar] = 1;
    tick(R2_OOZLA, 4);
    CHECK(s_memory[maktar] == 0);
    s_status.level = R2_OOZLA;
    s_map = 0;
    unlock(2);
    const r2_reward r = plan.reward[store];
    if (r.kind == R2R_COORD) {
        CHECK(s_map == ((uint32_t)1 << r.value));
    } else {
        CHECK(s_map == 0);
    }
    CHECK(s_save_size >= 16);
    // Had: the scene again gives nothing, and Maktar is the player's on Oozla too.
    s_map = 0;
    unlock(2);
    CHECK(s_map == 0);
    tick(R2_OOZLA, 5);
    CHECK(s_memory[maktar] == (start_maktar || (r.kind == R2R_COORD && r.value == 2)));

    // A level's own load: a planet the player has passes, one he has not stays off the map.
    int have = -1, lack = -1;
    for (int level = 1; level <= R2_YEEDIL; ++level) {
        const int had = (plan.start_planets >> level) & 1u;
        have = had && have < 0 ? level : have;
        lack = !had && level != (r.kind == R2R_COORD ? r.value : -1) && lack < 0 ? level : lack;
    }
    s_map = 0;
    s_status.level = have;
    unlock(have);
    CHECK(s_map == ((uint32_t)1 << have));
    s_map = 0;
    s_status.level = lack;
    unlock(lack);
    CHECK(s_map == 0);
    s_status.level = R2_SHIP_SHACK;
    unlock(R2_SHIP_SHACK);
    CHECK(s_map == ((uint32_t)1 << R2_SHIP_SHACK));

    // The tutorial's end anyway: Oozla's own load passes only with Oozla's coordinates.
    s_map = 0;
    s_status.level = R2_OOZLA;
    unlock(R2_OOZLA);
    CHECK(((s_map >> R2_OOZLA) & 1u) == ((plan.start_planets >> R2_OOZLA) & 1u));
    s_trigger_missing = 0;

    // With the reward trigger's hook point: the map is the player's, and only the trigger's
    // update sees Maktar's byte off while the store's place is not had.
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0);
    void (*trigger)(uint32_t) = (void (*)(uint32_t))hook_named("rac2.moby.item_reward_trigger.update");
    CHECK(trigger != NULL);
    if (trigger != NULL) {
        unlock = (void (*)(int32_t))hook_named("rac2.planet.unlock");
        tick(R2_ARANOS, 1);
        s_memory[maktar] = 1;
        // Oozla's store scene is Oozla's own copy of the reward trigger (class 3950): its place not
        // had, Maktar is off the map as Oozla loads and for 30 ticks of play, then left be.
        tick(R2_OOZLA, 2);
        CHECK(s_memory[maktar] == 0);
        for (int t = 0; t < 30; ++t) {
            tick(R2_OOZLA, 2);
        }
        s_memory[maktar] = 1;
        tick(R2_OOZLA, 2);
        CHECK(s_memory[maktar] == 1);
        s_trigger_saw = -1;
        trigger(0);
        CHECK(s_trigger_saw == 0 && s_memory[maktar] == 1);
        // The scene plays and unlocks Maktar: the place had, its reward given, the map the player's.
        s_trigger_unlock = 2;
        trigger(0);
        s_trigger_unlock = -1;
        CHECK(s_memory[maktar] == 1 || !(start_maktar || (r.kind == R2R_COORD && r.value == 2)));
        s_trigger_saw = -1;
        trigger(0);
        CHECK(s_trigger_saw == s_memory[maktar]); /* had: shown as it is */
        // Dobbo's Facility Terminal, no reward trigger, is done at its first update with Hrugis Cloud
        // on the map. Its place not had: by the ship, the map is left be; in the terminal's room (the
        // teleporter taken), Hrugis Cloud's byte is off and the terminal done put back to state 0;
        // out of the room again (or the place had), Hrugis Cloud is the player's.
        const uint32_t hrugis = disc->map + 10u;
        const uint32_t table = strcmp(disc->version, "ntsc2") == 0 ? 0x001B1ADCu : 0x001B1B5Cu;
        const uint32_t first = 0x002EC000u, terminal = first + 0x100u;
        uint8_t keep[12];
        memcpy(keep, s_memory + table, 12);
        set32(table, first);
        set32(table + 8u, first + 2u * 0x100u);
        const int16_t terminal_class = 3600;
        const float terminal_at[3] = {315.6f, 595.2f, 393.9f};
        memcpy(s_memory + terminal + 0xAAu, &terminal_class, 2);
        memcpy(s_memory + terminal + 0x10u, terminal_at, sizeof terminal_at);
        s_memory[terminal + 0x20u] = 9; /* done at the load: Hrugis Cloud on the map */
        const int hrugis_had = (plan.start_planets >> 10) & 1u;
        s_memory[hrugis] = 1;
        tick(R2_OOZLA, 3);
        CHECK(s_memory[hrugis] == 1);
        s_hero_at[0] = 474.0f, s_hero_at[1] = 252.0f, s_hero_at[2] = 409.2f; /* by the ship */
        tick(R2_DOBBO, 4);
        CHECK(s_memory[hrugis] == 1 && s_memory[terminal + 0x20u] == 9);
        s_hero_at[0] = 316.0f, s_hero_at[1] = 586.0f, s_hero_at[2] = 394.2f; /* the teleporter taken */
        tick(R2_DOBBO, 4);
        CHECK(s_memory[hrugis] == 0 && s_memory[terminal + 0x20u] == 0);
        s_memory[terminal + 0x20u] = 1; /* its sale started */
        tick(R2_DOBBO, 4);
        CHECK(s_memory[hrugis] == 0 && s_memory[terminal + 0x20u] == 1);
        s_hero_at[0] = 474.0f, s_hero_at[1] = 252.0f, s_hero_at[2] = 409.2f; /* the teleporter back */
        tick(R2_DOBBO, 4);
        CHECK(s_memory[hrugis] == (uint8_t)hrugis_had);
        s_memory[hrugis] = 1;
        s_hero_at[0] = 316.0f, s_hero_at[1] = 586.0f, s_hero_at[2] = 394.2f;
        tick(R2_DOBBO, 4);
        CHECK(s_memory[hrugis] == 0);
        tick(R2_SHIP_SHACK, 5); /* the Ship Shack's shortcut */
        CHECK(s_memory[hrugis] == (uint8_t)hrugis_had);
        tick(R2_DOBBO, 6);
        unlock(10); /* bought: the place had */
        s_memory[hrugis] = 1;
        tick(R2_DOBBO, 6);
        CHECK(s_memory[hrugis] == 1);
        memcpy(s_memory + table, keep, 12);
        memset(s_memory + first, 0, 2u * 0x100u);
        memset(s_hero_at, 0, sizeof s_hero_at);
        // The Jamming Array's end is no reward trigger, and did not play with Barlow on the map: its
        // place not had, Barlow is off the map on the Jamming Array only; its end (Barlow unlocked
        // there) has the place, and Barlow is left on the map after.
        const uint32_t barlow = disc->map + R2_BARLOW;
        s_memory[barlow] = 1;
        tick(R2_MAKTAR, 7);
        CHECK(s_memory[barlow] == 1);
        tick(R2_JAMMING_ARRAY, 8);
        CHECK(s_memory[barlow] == 0);
        unlock(R2_BARLOW); /* the towers destroyed: the place had */
        s_memory[barlow] = 1;
        tick(R2_JAMMING_ARRAY, 8);
        CHECK(s_memory[barlow] == 1);
        s_memory[barlow] = 0;
        // Siberius with Tabora on the map is as after the Thief: the truck's back door to him is
        // shut. Its place not had, Tabora is off the map on Siberius only; the Thief beaten (Tabora
        // unlocked there) has the place, and Tabora is left on the map after.
        const uint32_t tabora = disc->map + R2_TABORA;
        s_memory[tabora] = 1;
        tick(R2_TABORA, 7);
        CHECK(s_memory[tabora] == 1);
        tick(R2_SIBERIUS, 8);
        CHECK(s_memory[tabora] == 0);
        unlock(R2_TABORA); /* the Thief beaten: the place had */
        s_memory[tabora] = 1;
        tick(R2_SIBERIUS, 8);
        CHECK(s_memory[tabora] == 1);
        s_memory[tabora] = 0;
        // Maktar's Photo Booth, no reward trigger, waits with Endako off the map only: its place not
        // had, Endako is off the map by the booth, and the player's away from it; had, left be.
        const uint32_t endako = disc->map + R2_ENDAKO, booth = first + 0x100u;
        memcpy(s_memory + table, keep, 12);
        set32(table, first);
        set32(table + 8u, first + 2u * 0x100u);
        const int16_t booth_class = 3153;
        const float booth_at[3] = {510.0f, 432.0f, 110.0f};
        memcpy(s_memory + booth + 0xAAu, &booth_class, 2);
        memcpy(s_memory + booth + 0x10u, booth_at, sizeof booth_at);
        s_memory[booth + 0x20u] = 1;
        s_memory[endako] = 1;
        s_hero_at[0] = 100.0f, s_hero_at[1] = 100.0f, s_hero_at[2] = 50.0f; /* by the ship */
        tick(R2_MAKTAR, 9);
        CHECK(s_memory[endako] == 1);
        s_hero_at[0] = 515.0f, s_hero_at[1] = 430.0f, s_hero_at[2] = 110.0f; /* in the booth */
        tick(R2_MAKTAR, 9);
        CHECK(s_memory[endako] == 0);
        tick(R2_OOZLA, 10); /* another level: Endako the player's */
        CHECK(s_memory[endako] == (uint8_t)((plan.start_planets >> R2_ENDAKO) & 1u) || s_memory[endako] == 0);
        tick(R2_MAKTAR, 11);
        CHECK(s_memory[endako] == 0);
        unlock(R2_ENDAKO); /* its scene played: the place had */
        s_memory[endako] = 1;
        tick(R2_MAKTAR, 11);
        CHECK(s_memory[endako] == 1);
        s_memory[endako] = 0;
        // Todano's Rocket Silo, its own copy of the reward trigger, deletes itself at its first update
        // with Boldan on the map: its place not had, Boldan is off the map as Todano loads and for 30
        // ticks of play, then the player's; had, left be.
        const uint32_t boldan = disc->map + R2_BOLDAN;
        s_memory[boldan] = 1;
        tick(12 /* Todano */, 12);
        CHECK(s_memory[boldan] == 0);
        for (int t = 0; t < 29; ++t) {
            tick(12 /* Todano */, 12);
            CHECK(s_memory[boldan] == 0);
        }
        tick(12 /* Todano */, 12);
        s_memory[boldan] = 1;
        tick(12 /* Todano */, 12);
        CHECK(s_memory[boldan] == 1); /* the start over: the map the player's */
        tick(12 /* Todano */, 13); /* landed again */
        CHECK(s_memory[boldan] == 0);
#ifdef OPENRAC_UI_LIST
        // The Item Log (OpenRAC 1.43): an item of the Specials page opening a list, which when it
        // comes up names each shuffled place had and what it gave: the Rocket Silo not yet.
        CHECK(strcmp(s_log_label, "Item Log") == 0 && s_log_flags == OPENRAC_UI_LIST && s_log_fn != NULL);
        const int silo = location_of(R2K_COORD, 13);
        CHECK(silo >= 0 && log_row("Todano: Search Rocket Silo") == NULL);
#endif
        // Barlow's first hoverbike race: its scene's trigger is a copy too (Feltzin off the map as
        // Barlow loads), and the race won is the place had without the scene, once.
        {
            const uint32_t feltzin = disc->map + R2_FELTZIN;
            const uint8_t was = s_memory[feltzin];
            const int first = location_of(R2K_COORD, R2_FELTZIN);
            CHECK(first >= 0 && plan.shuffled[first]);
            s_memory[feltzin] = 1;
            tick(R2_BARLOW, 13);
            CHECK(s_memory[feltzin] == 0);
#ifdef OPENRAC_UI_LIST
            CHECK(log_row("Barlow: Hoverbike Race Transmission") == NULL);
#endif
            s_memory[disc->progress + 0x4Du] = 1;
            tick(R2_BARLOW, 13);
#ifdef OPENRAC_UI_LIST
            CHECK(log_row("Barlow: Hoverbike Race Transmission") != NULL);
            const int rows = s_log_count;
            tick(R2_BARLOW, 13);
            CHECK(log_row("Barlow: Hoverbike Race Transmission") != NULL && s_log_count == rows);
#endif
            s_memory[feltzin] = 1;
            tick(R2_BARLOW, 14);
            CHECK(s_memory[feltzin] == 1); /* had: the map the player's */
            s_memory[disc->progress + 0x4Du] = 0;
            s_memory[feltzin] = was;
        }
        unlock(R2_BOLDAN); /* its scene played: the place had */
        s_memory[boldan] = 1;
        tick(12 /* Todano */, 14);
        CHECK(s_memory[boldan] == 1);
#ifdef OPENRAC_UI_LIST
        // Had, it is there, with its reward named; a place whose name has the game's item after a
        // dash shows without it when no other place shares the rest ("... Store - Dynamo").
        if (plan.shuffled[silo]) {
            const char* got = log_row("Todano: Search Rocket Silo");
            CHECK(got != NULL && got[0] != 0);
            tick(12 /* Todano */, 14); /* a level's load's tick is not looked at: the next */
            log_row("Todano: Search Rocket Silo");
            // The last had, it is first; the order is kept with the save's data ("R2LO" after it).
            CHECK(strcmp(s_log_items[0].label, "Todano: Search Rocket Silo") == 0);
            uint32_t magic = 0;
            memcpy(&magic, s_save + 16, sizeof magic);
            CHECK(s_save_size >= 26u && magic == 0x52324C4Fu);
        }
        for (uint32_t k = 0; k < s_log_count; ++k) {
            CHECK(strcmp(s_log_items[k].label, "Oozla: Outside Megacorp Store - Dynamo") != 0);
        }
#endif
        s_memory[boldan] = 0;
        // Boldan's scene at Fizzwidget, the path's end, is its own copy too, with Aranos Prison: its
        // place not had, Aranos Prison is off the map as Boldan loads and for 30 ticks of play, then
        // the player's; had, left be.
        const uint32_t prison = disc->map + R2_ARANOS_PRISON;
        s_memory[prison] = 1;
        tick(R2_BOLDAN, 40);
        CHECK(s_memory[prison] == 0);
        for (int t = 0; t < 29; ++t) {
            tick(R2_BOLDAN, 40);
            CHECK(s_memory[prison] == 0);
        }
        tick(R2_BOLDAN, 40);
        s_memory[prison] = 1;
        tick(R2_BOLDAN, 40);
        CHECK(s_memory[prison] == 1); /* the map the player's */
        unlock(R2_ARANOS_PRISON); /* Fizzwidget found: the place had */
        tick(R2_BOLDAN, 41);
        CHECK(s_memory[prison] == 1);
        s_memory[prison] = 0;
        memcpy(s_memory + table, keep, 12);
        memset(s_memory + first, 0, 2u * 0x100u);
        memset(s_hero_at, 0, sizeof s_hero_at);
    }

    // The Thief beaten, the game flies to Tabora: on to the Ship Shack, once, Tabora's coordinates
    // had or not; a trip to Tabora from elsewhere is left alone.
    tick(R2_SIBERIUS, 20);
    s_travelled = -1;
    tick(R2_TABORA, 21);
    CHECK(s_travelled == R2_SHIP_SHACK);
    s_travelled = -1;
    tick(R2_TABORA, 21);
    CHECK(s_travelled == -1);
    tick(R2_SHIP_SHACK, 22);
    tick(R2_TABORA, 23);
    CHECK(s_travelled == -1);

    // Fizzwidget found, the game flies to Aranos Prison: on to the Ship Shack too.
    tick(R2_BOLDAN, 24);
    s_travelled = -1;
    tick(R2_ARANOS_PRISON, 25);
    CHECK(s_travelled == R2_SHIP_SHACK);

    // The prison's cell takes Clank's packs (and gives both, escaped before): out of it, by the
    // Ship Shack's buttons or the trip on, each pack is the player's as it was before the prison.
    const uint32_t heli = OWNED + R2_HELI_PACK, thruster = OWNED + R2_THRUSTER_PACK;
    tick(R2_BOLDAN, 26);
    s_memory[heli] = 1;
    s_memory[thruster] = 0;
    tick(R2_BOLDAN, 26);
    tick(R2_ARANOS_PRISON, 27);
    s_memory[heli] = 0;
    tick(R2_ARANOS_PRISON, 27);
    CHECK(s_memory[heli] == 0); /* in the cell, taken */
    tick(R2_SHIP_SHACK, 28);
    CHECK(s_memory[heli] == 1 && s_memory[thruster] == 0);
    s_memory[heli] = 0;
    tick(R2_BOLDAN, 29);
    tick(R2_ARANOS_PRISON, 30);
    s_memory[heli] = s_memory[thruster] = 1;
    tick(R2_SHIP_SHACK, 31);
    CHECK(s_memory[heli] == 0 && s_memory[thruster] == 0);
    s_memory[thruster] = 1; /* given out of the prison: his */
    tick(R2_OOZLA, 32);
    CHECK(s_memory[thruster] == 1);
    s_memory[thruster] = 0;
    s_coords = 0;
}

static void expected_name(r2_reward r, char* out, size_t size);

/* APRac2's Nanotech Boosts, OmniWrench upgrades and Hypnomatic Parts, in every seed. */
static void ap_places(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0);
    void (*progress)(void) = (void (*)(void))hook_named("rac2.hero.update_collection_progress");
    void (*maker)(uint32_t) = (void (*)(uint32_t))hook_named("rac2.moby.hypnomatic_maker.update");
    void (*part)(uint32_t) = (void (*)(uint32_t))hook_named("rac2.moby.hypnomatic_part.update");
    void (*tabora)(uint32_t) = (void (*)(uint32_t))hook_named("rac2.moby.tabora_wrench.update");
    void (*prison)(uint32_t) = (void (*)(uint32_t))hook_named("rac2.moby.prison_wrench.init");
    CHECK(progress && maker && part && tabora && prison);
    if (s_frame == NULL || !progress || !maker || !part || !tabora || !prison) {
        return;
    }
    r2_plan plan;
    plan_of(&plan);
    tick(R2_ARANOS, 1);
    tick(R2_ENDAKO, 2);

    // A boost picked up: its place had, its reward given; the game counts the boosts had.
    const int boost = location_of(R2K_NANOTECH, 1);
    CHECK(boost >= 0 && plan.shuffled[boost]);
    s_memory[disc->nanotech + 1] = 1;
    tick(R2_ENDAKO, 2);
    progress();
    CHECK(s_boosts_seen == (plan.reward[boost].kind == R2R_NANOTECH));
    CHECK(s_memory[disc->nanotech + 1] == 1);

    // Tabora's wrench seller: the sale is the place had, and the wrench keeps the player's level.
    const int tw = location_of(R2K_WRENCH, 0), pw = location_of(R2K_WRENCH, 1);
    CHECK(tw >= 0 && pw >= 0);
    s_memory[disc->subid + 10] = 0x0A;
    tabora(0x1000);
    CHECK(marked(tw));
    CHECK(s_memory[disc->subid + 10] == (plan.reward[tw].kind == R2R_WRENCH ? 0x4A : 0x0A));
    // Its message (the wrench upgrade's help) names the reward got, when it is no wrench upgrade;
    // elsewhere it is the game's.
    {
        int32_t (*text)(int32_t) = (int32_t (*)(int32_t))hook_named("rac2.text.by_id");
        char want[96], line[128];
        tick(R2_TABORA, 3);
        const r2_reward r = plan.reward[tw];
        expected_name(r, want, sizeof want);
        if (r.kind == R2R_WRENCH) {
            CHECK(strcmp(text_at(text(0x3100)), "Wrench Upgrade") == 0);
            CHECK(strcmp(text_at(text(0x3101)), "Your wrench has been upgraded!") == 0);
        } else {
            CHECK(strcmp(text_at(text(0x3100)), want) == 0);
            if (r.kind == R2R_COORD) {
                snprintf(line, sizeof line, "T%X", (unsigned)(0x11EF + r.value));
            } else {
                if (r.kind != R2R_ITEM && want[0] == 'A' && want[1] == ' ') {
                    want[0] = 'a';
                }
                snprintf(line, sizeof line, "You got %s\x0c%s\x08!", r.kind == R2R_ITEM ? "the " : "", want);
            }
            CHECK(strcmp(text_at(text(0x3101)), line) == 0);
            CHECK(strcmp(text_at(text(0x3102)), line) == 0);
        }
        tick(R2_ENDAKO, 4);
        CHECK(strcmp(text_at(text(0x3100)), "Wrench Upgrade") == 0);
    }
    // Had: the seller sees the wrench it sold, and sells nothing again.
    const uint8_t before = s_memory[disc->subid + 10];
    tabora(0x1000);
    CHECK(s_memory[disc->subid + 10] == before);
    // The prison's seller sells its own, at any level of the player's wrench.
    s_memory[disc->subid + 10] = 0x0A;
    prison(0x1000);
    CHECK(marked(pw));
    CHECK(s_memory[disc->subid + 10]
          == (plan.reward[pw].kind == R2R_WRENCH ? (plan.reward[tw].kind == R2R_WRENCH ? 0x4B : 0x4A) : 0x0A));

    // A part's pickup sees no Hypnomatic; the Hypnotist sees the parts had as rewards.
    s_memory[OWNED + R2_HYPNOMATIC] = 1;
    part(0x1000);
    CHECK(s_hypnomatic_seen == 0 && s_memory[OWNED + R2_HYPNOMATIC] == 1);
    s_memory[OWNED + R2_HYPNOMATIC] = 0;
    const int smolg = location_of(R2K_PART, 0);
    CHECK(smolg >= 0);
    tick(17, 3); /* Smolg */
    s_memory[disc->parts] = 1;
    tick(17, 3);
    maker(0x1000);
    int parts = 0;
    const int had_places[] = {boost, tw, pw, smolg};
    for (size_t k = 0; k < sizeof had_places / sizeof had_places[0]; ++k) {
        parts += plan.reward[had_places[k]].kind == R2R_PART;
    }
    CHECK(s_parts_seen == parts && s_memory[disc->parts] == (parts > 0));

    // The part bytes (the gadgets menu, the Hypnotist) are the parts had as rewards, the first ones
    // on; on Damosel its part's byte is off while its place is not had, and turned on there it is
    // that place had.
    static const uint32_t at[3] = {0, 2, 5};
    for (int k = 0; k < 3; ++k) {
        CHECK(s_memory[disc->parts + at[k]] == (k < parts));
    }
    const int dpart = location_of(R2K_PART, 1);
    CHECK(dpart >= 0 && plan.shuffled[dpart]);
    tick(18, 4);
    CHECK(s_memory[disc->parts + 2] == 0);
    tick(18, 4);
    s_memory[disc->parts + 2] = 1;
    tick(18, 4);
    parts += plan.reward[dpart].kind == R2R_PART;
    for (int k = 0; k < 3; ++k) {
        CHECK(s_memory[disc->parts + at[k]] == (k < parts));
    }
    tick(18, 5); /* had: no longer held off */
    CHECK(s_memory[disc->parts + 2] == (1 < parts));

    // "You got ...": the reward of the place got at, here; elsewhere the game's.
    int32_t (*text)(int32_t) = (int32_t (*)(int32_t))hook_named("rac2.text.by_id");
    CHECK(text != NULL);
    for (int item = 1; item < R2_ITEM_COUNT; ++item) { /* each item's record: its name */
        s_memory[disc->subid + (uint32_t)item] = (uint8_t)item;
        set32(disc->weapon_table + (uint32_t)item * 0xE0u + 0x08u, 0x1000u + (uint32_t)item);
    }
    char want[96], line[160];
    const int mapper = location_of(R2K_GIVE, R2_MAPPER);
    CHECK(mapper >= 0 && plan.shuffled[mapper]);
    static const struct { int id, place; } k_got[] = {{0x1292, 1}, {0x129F, 2}, {0x124A, 3}};
    for (size_t g = 0; text != NULL && g < 3; ++g) {
        const int place = k_got[g].place == 1 ? dpart : k_got[g].place == 2 ? mapper : boost;
        tick(r2_locations[place].level, 6);
        expected_name(plan.reward[place], want, sizeof want);
        if (plan.reward[place].kind != R2R_ITEM && want[0] == 'A' && want[1] == ' ') {
            want[0] = 'a';
        }
        snprintf(line, sizeof line, "You got %s\x0c%s\x08!", plan.reward[place].kind == R2R_ITEM ? "the " : "",
                 want);
        CHECK(strcmp(text_at(text(k_got[g].id)), line) == 0);
    }
    // A boost picked up (a platinum bolt alike): the game asks its "You got" before the tick that counts it.
    int picked = -1;
    for (size_t i = 0; i < r2_location_count && picked < 0; ++i) {
        if (r2_locations[i].kind == R2K_NANOTECH && plan.shuffled[i] && !s_memory[disc->nanotech + r2_locations[i].key]) {
            picked = (int)i;
        }
    }
    CHECK(picked >= 0);
    if (text != NULL && picked >= 0) {
        tick(r2_locations[picked].level, 6);
        s_memory[disc->nanotech + r2_locations[picked].key] = 1;
        expected_name(plan.reward[picked], want, sizeof want);
        if (plan.reward[picked].kind != R2R_ITEM && want[0] == 'A' && want[1] == ' ') {
            want[0] = 'a';
        }
        snprintf(line, sizeof line, "You got %s\x0c%s\x08!", plan.reward[picked].kind == R2R_ITEM ? "the " : "", want);
        CHECK(strcmp(text_at(text(0x124A)), line) == 0);
        tick(r2_locations[picked].level, 6);
        CHECK(strcmp(text_at(text(0x124A)), line) == 0); /* counted: still its */
    }
    if (text != NULL) {
        tick(R2_OOZLA, 7);
        snprintf(line, sizeof line, "You got the \x0cItem%d\x08!", R2_MAPPER);
        CHECK(strcmp(text_at(text(0x129F)), line) == 0);
    }

    // Data from before R2V3 (R2V2): the parts' places had are the part bytes as they were then.
    CHECK(s_save_size >= 16 && get32_of(s_save) == 0x52325633u); /* the order may be after */
    uint32_t bits[2] = {get32_of(s_save + 8), get32_of(s_save + 12)};
    const uint32_t v2 = 0x52325632u;
    memcpy(s_save, &v2, 4);
    memset(s_save + 8, 0, 8); /* nothing had in the data */
    memset(s_memory + disc->progress + 0xB8u, 0, 8); /* nor in the save (from before 2.7.16) */
    s_memory[disc->parts] = 0;
    s_memory[disc->parts + 2] = 1;
    s_memory[disc->parts + 5] = 0;
    tick(R2_OOZLA, 8);
    CHECK(get32_of(s_save) == 0x52325633u && (get32_of(s_save + 8) | get32_of(s_save + 12)) != 0);
    const int after = parts - (plan.reward[smolg].kind == R2R_PART); /* Smolg's place no longer had */
    tick(18, 9);
    CHECK(s_memory[disc->parts + 2] == (1 < after)); /* Damosel's had (from the byte): not held off */
    tick(17, 10);
    CHECK(s_memory[disc->parts] == 0); /* Smolg's not had (its byte was off): held off */
    (void)bits;
}

/* New games only: a save with no tag or another seed's is the game's own throughout. */
static void new_games_only(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    s_new_game_only = 1;
    s_seed = "going commando";
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
    if (s_frame == NULL) {
        s_new_game_only = 0;
        return;
    }
    r2_plan plan;
    plan_of(&plan);
    char code[RANDO_CODE_SIZE];
    rando_encode(&plan.settings, code);
    const uint32_t tag = rando_seed_tag(code);

    const int xi = give_place(R2_DYNAMO);
    const int xr = item_reward(&plan, xi);
    static const uint8_t k_clock[8] = {0, 0x05, 0x10, 0x23, 0, 0x08, 0x11, 0x26};

    // A saved game with no tag: the game's own.
    memcpy(s_memory + disc->clock, k_clock, 8);
    tick(1, 10);
    CHECK(get32(MARK_TAG) == 0);
    give(R2_DYNAMO);
    CHECK(s_memory[OWNED + R2_DYNAMO] == 1 && get32(MARK_BITS) == 0);

    // A new game (clock zero): tagged at its first tick, then randomized.
    memset(s_memory + disc->clock, 0, 8);
    memset(s_memory + OWNED, 0, R2_ITEM_COUNT);
    tick(0, 11);
    CHECK(get32(MARK_TAG) == tag);
    give(R2_DYNAMO);
    CHECK(s_memory[OWNED + (uint32_t)xr] == 1);
    CHECK(marked(xi));

    // A saved game with no tag, loaded: still the game's own (the port's save_slot_current, -1 on
    // Going Commando for a save loaded too, is not asked).
    memset(s_memory + MARK_TAG, 0, 8); // the tag and the places had: a game of its own
    memset(s_memory + OWNED, 0, R2_ITEM_COUNT);
    memcpy(s_memory + disc->clock, k_clock, 8);
    tick(R2_OOZLA, 12); /* a save is never on Aranos but New Game's own (below) */
    CHECK(get32(MARK_TAG) == 0);
    // Load Game runs New Game too, before it unpacks the save: a save loaded (not on Aranos) with no
    // tag is still the game's own.
    void (*new_game)(void) = (void (*)(void))hook_named("rac2.save.new_game");
    CHECK(new_game != NULL);
    if (new_game != NULL) {
        new_game();
    }
    tick(R2_ENDAKO, 13);
    CHECK(get32(MARK_TAG) == 0);
    // A new game whose clock buffer is already stamped: New Game ran and it is on Aranos, so it is
    // tagged and randomized all the same.
    if (new_game != NULL) {
        new_game();
    }
    tick(R2_ARANOS, 14);
    CHECK(get32(MARK_TAG) == tag);
    // New Game's own save (the game writes it as the tutorial starts, before the tag), loaded: on
    // Aranos with no tag, New Game not run since, it is a new game, tagged and randomized.
    memset(s_memory + MARK_TAG, 0, 8);
    tick(R2_ENDAKO, 15);
    CHECK(get32(MARK_TAG) == 0);
    tick(R2_ARANOS, 16);
    CHECK(get32(MARK_TAG) == tag);
    give(R2_DYNAMO);
    CHECK(s_memory[OWNED + (uint32_t)xr] == 1);
    s_new_game_only = 0;
}

/* A blank Seed setting: each new game its own seed (same settings), and a save of one goes on with
 * its own when loaded, though the seed in play changed since. */
static void seed_per_new_game(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    s_new_game_only = 1;
    s_seed = "";
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
    void (*new_game)(void) = (void (*)(void))hook_named("rac2.save.new_game");
    CHECK(new_game != NULL);
    if (s_frame == NULL || new_game == NULL) {
        s_new_game_only = 0;
        s_seed = "going commando";
        return;
    }
    static const uint8_t k_clock[8] = {0, 0x05, 0x10, 0x23, 0, 0x08, 0x11, 0x26};
    const int xi = give_place(R2_DYNAMO);
    uint32_t tags[3];
    for (int g = 0; g < 3; ++g) {
        // A new game: New Game, then Aranos.
        memset(s_memory + disc->progress, 0, 0x100);
        memset(s_memory + disc->clock, 0, 8);
        memset(s_memory + OWNED, 0, R2_ITEM_COUNT);
        new_game();
        tick(R2_ARANOS, 100u + (uint32_t)g);
        tags[g] = get32(MARK_TAG);
        CHECK(tags[g] != 0);
        for (int h = 0; h < g; ++h) {
            CHECK(tags[g] != tags[h]); /* each its own seed */
        }
    }
    // The first game's save, loaded (Load Game runs New Game, then the save, off Aranos): its own
    // seed again, so it is randomized.
    memset(s_memory + disc->progress, 0, 0x100);
    set32(MARK_TAG, tags[0]);
    memcpy(s_memory + disc->clock, k_clock, 8);
    memset(s_memory + OWNED, 0, R2_ITEM_COUNT);
    new_game();
    tick(R2_ENDAKO, 200);
    CHECK(get32(MARK_TAG) == tags[0]);
    give(R2_DYNAMO);
    CHECK(marked(xi));
    // A save of the first game, loaded while another game's seed plays: its data (the places had
    // kept there, R2V3) is that save's still, through the seed's switch and the ticks after.
    {
        const uint32_t kept[4] = {0x52325633u, tags[0], 0x00080001u, 0x00000100u};
        memcpy(s_save, kept, sizeof kept);
        s_save_size = sizeof kept;
        memset(s_memory + disc->progress, 0, 0x100);
        memset(s_memory + disc->clock, 0, 8);
        memset(s_memory + OWNED, 0, R2_ITEM_COUNT);
        new_game();
        tick(R2_ARANOS, 150);
        CHECK(get32(MARK_TAG) != 0 && get32(MARK_TAG) != tags[0]); /* a new game, its own seed */
        memcpy(s_save, kept, sizeof kept); /* then the first game's save, loaded */
        s_save_size = sizeof kept;
        memset(s_memory + disc->progress, 0, 0x100);
        set32(MARK_TAG, tags[0]);
        memcpy(s_memory + disc->clock, k_clock, 8);
        new_game();
        for (uint32_t t = 0; t < 4; ++t) {
            s_status.phase = t == 0 ? OPENRAC_PLAY_LOADING : OPENRAC_PLAY_PLAYING;
            s_status.level = R2_ENDAKO;
            s_status.loads = 151;
            s_frame(NULL);
        }
        uint32_t now[4];
        memcpy(now, s_save, sizeof now);
        CHECK(now[1] == tags[0] && (now[2] & 0x00080001u) == 0x00080001u);
        // ...and in the game's own save (the story bytes' +0xB8), as the tag is.
        CHECK(get32(disc->progress + 0xB8u) == now[2] && get32(disc->progress + 0xBCu) == now[3]);

        // Going Commando's host never gives a loaded save's data back (it cannot say which save
        // the game plays): the next start, that save loaded, has its places had from the save.
        const uint32_t lo = get32(disc->progress + 0xB8u), hi = get32(disc->progress + 0xBCu);
        CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0);
        s_save_size = 0;
        memset(s_save, 0, sizeof kept);
        memset(s_memory + disc->progress, 0, 0x100);
        set32(MARK_TAG, tags[0]);
        set32(disc->progress + 0xB8u, lo);
        set32(disc->progress + 0xBCu, hi);
        memcpy(s_memory + disc->clock, k_clock, 8);
        new_game();
        for (uint32_t t = 0; t < 4; ++t) {
            s_status.phase = t == 0 ? OPENRAC_PLAY_LOADING : OPENRAC_PLAY_PLAYING;
            s_status.level = R2_ENDAKO;
            s_status.loads = 152;
            s_frame(NULL);
        }
        CHECK(get32(disc->progress + 0xB8u) == lo && get32(disc->progress + 0xBCu) == hi);
        CHECK((lo & 0x00080001u) == 0x00080001u); /* not the parts' alone, written over */
    }
    // A save of a seed this mod never rolled: the game's own.
    memset(s_memory + disc->progress, 0, 0x100);
    set32(MARK_TAG, 0x12345678u);
    memset(s_memory + OWNED, 0, R2_ITEM_COUNT);
    new_game();
    tick(R2_ENDAKO, 201);
    give(R2_DYNAMO);
    CHECK(s_memory[OWNED + R2_DYNAMO] == 1 && !marked(xi));
    // The next start remembers the seed played last, and still knows every save's.
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0);
    memset(s_memory + disc->progress, 0, 0x100);
    set32(MARK_TAG, tags[2]);
    memset(s_memory + OWNED, 0, R2_ITEM_COUNT);
    new_game();
    tick(R2_ENDAKO, 300);
    give(R2_DYNAMO);
    CHECK(marked(give_place(R2_DYNAMO)));
    s_new_game_only = 0;
    s_seed = "going commando";
}

/* Barlow's elevator: up while the Thermanator is the player's, down while it is not, though the
 * inventor's place was bought. */
/* The level's moby array from the disc's moby table (as in the game), or none (the inventor's slot
 * then). A moby deleted before the elevator's slot (state 0xFD) in both. */
static void thermanator_elevator_with(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc,
                                      int with_table) {
    s_disc = disc;
    const uint32_t table = strcmp(disc->version, "ntsc2") == 0 ? 0x001B1ADCu : 0x001B1B5Cu;
    uint8_t keep[12];
    memcpy(keep, s_memory + table, 12);
    if (with_table) {
        set32(table, MOBY_BASE);
        set32(table + 8u, MOBY_BASE + 16u * 0x100u);
    } else {
        memset(s_memory + table, 0, 12);
    }
    s_memory[MOBY_BASE + 2u * 0x100u + 0x20u] = 0xFDu;
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
    void (*inventor)(uint32_t) = (void (*)(uint32_t))hook_named("rac2.moby.thermanator_seller.update");
    CHECK(inventor != NULL);
    if (inventor == NULL || s_frame == NULL) {
        return;
    }
    r2_plan plan;
    plan_of(&plan);
    const int place = give_place(R2_THERMANATOR);
    const r2_reward reward = place >= 0 ? plan.reward[place] : (r2_reward){R2R_NONE, 0};
    const uint32_t me = MOBY_BASE + INVENTOR_SLOT * 0x100u, elevator = MOBY_BASE + ELEVATOR_SLOT * 0x100u;
    const uint32_t nibble = disc->nibbles + (ELEVATOR_UID >> 1) + (get32(disc->map_index) << 10);
    set32(me + 0x68u, 0x002D1000u);
    set32(0x002D1000u + 0x124u, ELEVATOR_SLOT);
    set32(elevator + 0x68u, 0x002D0000u);
    const int16_t uid = ELEVATOR_UID;
    memcpy(s_memory + elevator + 0xB2u, &uid, 2);
    // A level's start with the elevator down: its flags set, its nibble's bits too.
    #define ELEVATOR_DOWN()                                                                                 do {                                                                                                    s_memory[elevator + 0x20u] = 2;  s_memory[elevator + 0xBCu] = 0;                                    set32(0x002D0000u + 0x9Cu, 7);                                                                      s_memory[disc->collected_a + 0x464u + ELEVATOR_UID] = 1;                                            s_memory[disc->collected_b + 0x464u + ELEVATOR_UID] = 1;                                            s_memory[nibble] = 0x77;                                                                            s_memory[me + 0x20u] = 0;                                                                       } while (0)
    #define ELEVATOR_IS_DOWN()                                                                              (s_memory[elevator + 0x20u] == 2 && s_memory[elevator + 0xBCu] == 0 && get32(0x002D0000u + 0x9Cu) == 7                                  && s_memory[disc->collected_a + 0x464u + ELEVATOR_UID] == 1                                         && s_memory[disc->collected_b + 0x464u + ELEVATOR_UID] == 1 && s_memory[nibble] == 0x77)
    tick(R2_BARLOW, 400);
    s_memory[OWNED + R2_THERMANATOR] = 0;
    ELEVATOR_DOWN();
    inventor(me);
    CHECK(ELEVATOR_IS_DOWN() && s_memory[me + 0x20u] == 2); /* for sale, the elevator down */
    // Bought: the place's reward. Not the Thermanator: the elevator stays down.
    s_buy = 1;
    inventor(me);
    CHECK(marked(place));
    if (!(reward.kind == R2R_ITEM && reward.value == R2_THERMANATOR)) {
        CHECK(s_memory[OWNED + R2_THERMANATOR] == 0 && ELEVATOR_IS_DOWN());
        // The next level start: the inventor done (its place bought), the elevator still down.
        ELEVATOR_DOWN();
        inventor(me);
        CHECK(s_memory[me + 0x20u] == 0xFDu && ELEVATOR_IS_DOWN());
    }
    // The Thermanator the player's (as a reward elsewhere): the elevator up, as the game has it.
    s_memory[OWNED + R2_THERMANATOR] = 1;
    ELEVATOR_DOWN();
    inventor(me);
    CHECK(get32(0x002D0000u + 0x9Cu) == 0);
    // The Thermanator the player's, the place not bought: up too (the game would not, then).
    memset(s_memory + MARK_BITS, 0, 8);
    CHECK(!marked(place));
    ELEVATOR_DOWN();
    inventor(me);
    CHECK(get32(0x002D0000u + 0x9Cu) == 0 && s_memory[disc->collected_a + 0x464u + ELEVATOR_UID] == 0);
    s_memory[OWNED + R2_THERMANATOR] = 0;
    s_memory[MOBY_BASE + 2u * 0x100u + 0x20u] = 0;
    memcpy(s_memory + table, keep, 12);
    #undef ELEVATOR_DOWN
    #undef ELEVATOR_IS_DOWN
}

static void thermanator_elevator(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    thermanator_elevator_with(load, mod, disc, 1);
    thermanator_elevator_with(load, mod, disc, 0);
}

/* Boldan Nanotech at any hour: on, the boost the clock hides on an odd hour shown again on Boldan;
 * off (the default), the game's own. A moby array of four: the clock, its two hands and the boost. */
/* Maktar's, Joba's and Tabora's landings: the item (the Electrolyzer, the Infiltrator, the Glider) hidden while the
 * level loads and for 30 ticks of play after, then the player's again; other levels left alone. */
static void landing_hide(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
    if (s_frame == NULL) {
        return;
    }
    static const struct { int level, item; } k_cases[] = {{R2_MAKTAR, R2_ELECTROLYZER}, {R2_JOBA, R2_INFILTRATOR}, {R2_TABORA, R2_GLIDER}};
    uint32_t loads = 800;
    for (size_t c = 0; c < sizeof k_cases / sizeof k_cases[0]; ++c) {
        const int item = k_cases[c].item;
        s_memory[OWNED + item] = 1;
        tick(R2_OOZLA, loads++);
        CHECK(s_memory[OWNED + item] == 1);
        const uint32_t landing = loads++;
        tick(k_cases[c].level, landing);
        CHECK(s_memory[OWNED + item] == 0);
        for (int t = 1; t < 30; ++t) {
            tick(k_cases[c].level, landing);
        }
        CHECK(s_memory[OWNED + item] == 1);
        // Not owned: nothing hidden, nothing given.
        s_memory[OWNED + item] = 0;
        tick(R2_OOZLA, loads++);
        tick(k_cases[c].level, loads++);
        CHECK(s_memory[OWNED + item] == 0);
        for (int t = 0; t < 40; ++t) {
            tick(k_cases[c].level, loads - 1u);
        }
        CHECK(s_memory[OWNED + item] == 0);
        // Leaving mid-hide gives it back.
        s_memory[OWNED + item] = 1;
        tick(R2_OOZLA, loads++);
        tick(k_cases[c].level, loads++);
        CHECK(s_memory[OWNED + item] == 0);
        tick(R2_OOZLA, loads++);
        CHECK(s_memory[OWNED + item] == 1);
        s_memory[OWNED + item] = 0;
    }
    // Barlow's spot by the inventor and Oozla's by the Tractor Beam's seller: with the item owned,
    // its story byte (+0x12, +0x9B) set, so the hero lands by his ship; not owned, the game's. The
    // item not hidden.
    static const struct { int level, item; uint32_t done; } k_spots[] = {
        {R2_BARLOW, R2_THERMANATOR, 0x12u}, {R2_OOZLA, R2_TRACTOR_BEAM, 0x9Bu}};
    for (size_t c = 0; c < 2; ++c) {
        const uint32_t spot = disc->progress + k_spots[c].done;
        const int item = k_spots[c].item;
        s_memory[spot] = 0;
        s_memory[OWNED + item] = 0;
        tick(k_spots[c].level, loads++);
        CHECK(s_memory[spot] == 0);
        s_memory[OWNED + item] = 1;
        tick(R2_ENDAKO, loads++);
        CHECK(s_memory[spot] == 1);
        s_memory[spot] = 0;
        tick(k_spots[c].level, loads++);
        CHECK(s_memory[spot] == 1 && s_memory[OWNED + item] == 1);
        s_memory[spot] = 0;
        s_memory[OWNED + item] = 0;
    }
}

/* A platinum bolt picked up: the game asks its "You got a Platinum Bolt!" (0x124B) before it turns
 * the bolt's record on. The place of the platinum bolt moby the hero touches (its vars' first word
 * its record, of the level's four), not another bolt's far off; the hero by none, the game's text. */
static void platinum_touched(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    s_platinum = 1;
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
    int32_t (*text)(int32_t) = (int32_t (*)(int32_t))hook_named("rac2.text.by_id");
    CHECK(text != NULL);
    if (s_frame == NULL || text == NULL) {
        s_platinum = 0;
        return;
    }
    r2_plan plan;
    plan_of(&plan);
    int place = -1;
    for (size_t i = 0; i < r2_location_count && place < 0; ++i) {
        const r2_location* l = &r2_locations[i];
        if (l->kind == R2K_PLATINUM && plan.shuffled[i] && l->key >= l->level * 4 && l->key < l->level * 4 + 4
            && plan.reward[i].kind != R2R_PLATINUM) {
            place = (int)i;
        }
    }
    CHECK(place >= 0);
    if (place < 0) {
        s_platinum = 0;
        return;
    }
    const r2_location* l = &r2_locations[place];
    const int index = l->key - l->level * 4;
    tick(R2_ARANOS, 1);
    tick(l->level, 2);
    for (int item = 1; item < R2_ITEM_COUNT; ++item) { /* each item's record: its name */
        s_memory[disc->subid + (uint32_t)item] = (uint8_t)item;
        set32(disc->weapon_table + (uint32_t)item * 0xE0u + 0x08u, 0x1000u + (uint32_t)item);
    }

    const uint32_t table = strcmp(disc->version, "ntsc2") == 0 ? 0x001B1ADCu : 0x001B1B5Cu;
    const uint32_t first = 0x002EC000u, vars = 0x002ED000u;
    uint8_t keep[12];
    memcpy(keep, s_memory + table, 12);
    set32(table, first);
    set32(table + 8u, first + 2u * 0x100u);
    const float close_by[3] = {101.0f, 200.0f, 50.0f}, away[3] = {100.0f, 240.0f, 50.0f};
    for (uint32_t k = 0; k < 2; ++k) {
        const uint32_t moby = first + k * 0x100u;
        const int16_t bolt = 0x46E;
        memcpy(s_memory + moby + 0xAAu, &bolt, 2);
        memcpy(s_memory + moby + 0x10u, k == 0 ? away : close_by, sizeof close_by);
        s_memory[moby + 0x20u] = 1;
        set32(moby + 0x68u, vars + k * 0x10u);
        set32(vars + k * 0x10u, k == 0 ? (uint32_t)((index + 1) % 4) : (uint32_t)index);
    }
    char want[96], line[128];
    expected_name(plan.reward[place], want, sizeof want);
    if (plan.reward[place].kind != R2R_ITEM && want[0] == 'A' && want[1] == ' ') {
        want[0] = 'a';
    }
    snprintf(line, sizeof line, "You got %s\x0c%s\x08!", plan.reward[place].kind == R2R_ITEM ? "the " : "", want);
    s_hero_at[0] = 100.0f, s_hero_at[1] = 200.0f, s_hero_at[2] = 50.0f;
    CHECK(s_memory[disc->platinum + l->key] == 0);
    CHECK(strcmp(text_at(text(0x124B)), line) == 0);
    s_hero_at[1] = 100.0f; /* by no bolt */
    CHECK(strcmp(text_at(text(0x124B)), "You got a \x0cPlatinum Bolt\x08!") == 0);

    // The bolt whose place gives no platinum bolt is had with no pickup scene (+0xC of its vars set);
    // a bolt whose place gives a platinum bolt, or that is no place, keeps the game's scene.
    int other = -1;
    for (int j = 0; j < 4 && other < 0; ++j) {
        const int at = location_of(R2K_PLATINUM, l->level * 4 + j);
        if (j != index && (at < 0 || !plan.shuffled[at] || plan.reward[at].kind == R2R_PLATINUM)) {
            other = j;
        }
    }
    CHECK(other >= 0);
    set32(vars, (uint32_t)other);
    tick(l->level, 2);
    uint16_t quick = 0;
    memcpy(&quick, s_memory + vars + 0x10u + 0xCu, 2);
    CHECK(quick == 1);
    memcpy(&quick, s_memory + vars + 0xCu, 2);
    CHECK(quick == 0);

    memcpy(s_memory + table, keep, 12);
    memset(s_memory + first, 0, 2u * 0x100u);
    memset(s_memory + vars, 0, 2u * 0x10u);
    memset(s_hero_at, 0, sizeof s_hero_at);
    s_platinum = 0;
}

static void boldan_any_hour(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    const uint32_t table = strcmp(disc->version, "ntsc2") == 0 ? 0x001B1ADCu : 0x001B1B5Cu;
    const uint32_t first = 0x002E0000u, vars = 0x002E1000u, class_data = 0x002E2000u;
    const uint32_t boost = first + 3u * 0x100u;
    for (int on = 0; on < 2; ++on) {
        s_boldan_any_hour = on;
        openrac_api api = make_api(disc->version);
        CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
        if (s_frame == NULL) {
            break;
        }
        uint8_t keep[12];
        memcpy(keep, s_memory + table, 12);
        set32(table, first);
        set32(table + 8u, first + 4u * 0x100u);
        set32(first + 0x68u, vars);
        const int16_t classes[4] = {0x0E9E, 0x0E9F, 0x0EA0, 0x11C4};
        for (int k = 0; k < 4; ++k) {
            memcpy(s_memory + first + (uint32_t)k * 0x100u + 0xAAu, &classes[k], 2);
        }
        set32(vars + 0x10u, first + 0x100u);
        set32(vars + 0x14u, first + 0x200u);
        set32(vars + 0x28u, 3);
        set32(boost + 0x24u, class_data);
        set32(class_data + 0x10u, 0x00630000u);
        static const struct { int level, hour; } k_cases[] = {{13, 3}, {13, 4}, {13, 15}, {12, 3}};
        for (size_t c = 0; c < 4; ++c) {
            set32(vars, (uint32_t)k_cases[c].hour);
            s_memory[boost + 0x20u] = 1;
            const uint16_t hidden = 0x0043;
            memcpy(s_memory + boost + 0x34u, &hidden, 2);
            set32(boost + 0x98u, 0);
            tick(k_cases[c].level, 700u + (uint32_t)c);
            uint16_t flags;
            memcpy(&flags, s_memory + boost + 0x34u, 2);
            const int shown = on && k_cases[c].level == 13 && (k_cases[c].hour & 1);
            CHECK(flags == (shown ? 0x1000 : 0x0043) && get32(boost + 0x98u) == (shown ? 0x00630000u : 0));
        }
        // Collected (its state past 1): left alone.
        set32(vars, 3);
        s_memory[boost + 0x20u] = 2;
        tick(13, 710);
        uint16_t flags;
        memcpy(&flags, s_memory + boost + 0x34u, 2);
        CHECK(flags == 0x0043);
        memcpy(s_memory + table, keep, 12);
    }
    s_boldan_any_hour = 0;
}

/* Skip Clank sections: Clank on Endako, then Aranos Prison's two sections, is put at each one's end
 * for 3 ticks; off, as Ratchet, or Endako's section done, he stays. */
static float hero_x(const r2_disc* disc) {
    float x;
    memcpy(&x, s_memory + disc->clank_off - 0x24FCu + 0x80u, sizeof x);
    return x;
}

static void skip_clank(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    const uint32_t at = disc->clank_off - 0x24FCu + 0x80u;
    for (int on = 0; on < 2; ++on) {
        s_skip_clank = on;
        openrac_api api = make_api(disc->version);
        CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
        if (s_frame == NULL) {
            break;
        }
        memset(s_memory + at, 0, 12);
        s_hero_state = 0; /* Ratchet */
        tick(R2_ENDAKO, 800);
        CHECK(hero_x(disc) == 0.0f);
        s_hero_state = 63;
        tick(R2_ENDAKO, 800);
        CHECK(hero_x(disc) == (on ? 212.3f : 0.0f));
        for (int k = 0; k < 3; ++k) {
            memset(s_memory + at, 0, 12);
            tick(R2_ENDAKO, 800);
        }
        CHECK(hero_x(disc) == 0.0f); /* 3 ticks, then left */
        s_hero_state = 0;
        tick(R2_ENDAKO, 800);
        s_memory[disc->progress + 0x08u] = 1; /* Ratchet back: done */
        s_hero_state = 63;
        tick(R2_ENDAKO, 800);
        CHECK(hero_x(disc) == 0.0f);
        s_memory[disc->progress + 0x08u] = 0;
        tick(R2_ARANOS_PRISON, 801);
        CHECK(hero_x(disc) == (on ? 344.7f : 0.0f));
        s_hero_state = 0;
        tick(R2_ARANOS_PRISON, 801);
        s_memory[disc->progress + 0x29u] = 1;
        memset(s_memory + at, 0, 12);
        s_hero_state = 64;
        tick(R2_ARANOS_PRISON, 801);
        CHECK(hero_x(disc) == (on ? 344.8f : 0.0f));
        s_memory[disc->progress + 0x29u] = 0;
        memset(s_memory + at, 0, 12);
        s_hero_state = 0;
    }
    s_skip_clank = 0;
}

/* Endako's apartment: the Swingshot's place had here, no Swingshot, playing for 30 ticks: the hero is
 * put on the Swingshot course's end pad for 3 ticks; with the Swingshot (a new visit), he stays. */
static void endako_apartment(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
    if (s_frame == NULL) {
        return;
    }
    r2_plan plan;
    plan_of(&plan);
    const int place = give_place(R2_SWINGSHOT);
    CHECK(place >= 0 && plan.shuffled[place]);

    const uint32_t at = disc->clank_off - 0x24FCu + 0x80u;
    s_hero_state = 0;
    memset(s_memory + at, 0, 12);
    tick(R2_ENDAKO, 900);
    set32(MARK_BITS, get32(MARK_BITS) | (1u << mark_bit(place))); /* the apartment's give */
    for (int k = 0; k < 30; ++k) {
        tick(R2_ENDAKO, 900);
        CHECK(hero_x(disc) == 0.0f);
    }
    tick(R2_ENDAKO, 900);
    CHECK(hero_x(disc) == 356.66f); /* the course's end pad */
    for (int k = 0; k < 2; ++k) {
        memset(s_memory + at, 0, 12);
        tick(R2_ENDAKO, 900);
        CHECK(hero_x(disc) == 356.66f);
    }
    memset(s_memory + at, 0, 12);
    tick(R2_ENDAKO, 900);
    CHECK(hero_x(disc) == 0.0f); /* 3 ticks, then left */

    set32(MARK_BITS, get32(MARK_BITS) & ~(1u << mark_bit(place)));
    s_memory[OWNED + R2_SWINGSHOT] = 1;
    tick(R2_ENDAKO, 901); /* a new visit, the Swingshot owned */
    tick(R2_ENDAKO, 901);
    set32(MARK_BITS, get32(MARK_BITS) | (1u << mark_bit(place)));
    for (int k = 0; k < 40; ++k) {
        tick(R2_ENDAKO, 901);
        CHECK(hero_x(disc) == 0.0f);
    }
    s_memory[OWNED + R2_SWINGSHOT] = 0;
}

/* Clank's part of Endako done here (the story's +0x08) with neither pack: on the pad by Slim Cognito's
 * ship for 3 ticks, not in a scene; with either pack, or done before this visit, he stays. */
static void endako_clank_end(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
    if (s_frame == NULL) {
        return;
    }
    static const int packs[4][2] = {{0, 0}, {1, 0}, {0, 1}, {0, 0}};
    const uint32_t at = disc->clank_off - 0x24FCu + 0x80u;
    uint8_t* done = s_memory + disc->progress + 0x08u;
    const uint8_t heli = s_memory[OWNED + R2_HELI_PACK], thruster = s_memory[OWNED + R2_THRUSTER_PACK];

    for (int c = 0; c < 4; ++c) {
        const uint32_t loads = 910u + (uint32_t)c;
        const int moved = c == 0;
        s_memory[OWNED + R2_HELI_PACK] = (uint8_t)packs[c][0];
        s_memory[OWNED + R2_THRUSTER_PACK] = (uint8_t)packs[c][1];
        *done = c == 3; /* the last: done before this visit */
        s_hero_state = 97;
        memset(s_memory + at, 0, 12);
        tick(R2_ENDAKO, loads);
        tick(R2_ENDAKO, loads);
        *done = 1;
        for (int k = 0; k < 40; ++k) {
            tick(R2_ENDAKO, loads);
            CHECK(hero_x(disc) == 0.0f); /* the scene */
        }
        s_hero_state = 0;
        for (int k = 0; k < 30; ++k) {
            tick(R2_ENDAKO, loads);
            CHECK(hero_x(disc) == 0.0f);
        }
        for (int k = 0; k < 3; ++k) {
            memset(s_memory + at, 0, 12);
            tick(R2_ENDAKO, loads);
            CHECK(hero_x(disc) == (moved ? 295.79f : 0.0f));
        }
        memset(s_memory + at, 0, 12);
        tick(R2_ENDAKO, loads);
        CHECK(hero_x(disc) == 0.0f);
    }
    *done = 0;
    s_memory[OWNED + R2_HELI_PACK] = heli;
    s_memory[OWNED + R2_THRUSTER_PACK] = thruster;
}

/* Joba's Infiltrator locks: marked solved in their nibbles (an odd spawn id's the high half), and a
 * lock waiting for the player (state 1) put back to its first update, to open; elsewhere, none. */
#define LOCK_SLOT 12u
#define LOCK_UID 77
static void joba_lock(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
    void (*seller)(uint32_t) = (void (*)(uint32_t))hook_named("rac2.moby.levitator_seller.update");
    CHECK(seller != NULL);
    if (seller == NULL || s_frame == NULL) {
        return;
    }
    const uint32_t lock = MOBY_BASE + LOCK_SLOT * 0x100u;
    const int16_t uid = LOCK_UID;
    memcpy(s_memory + lock + 0xB2u, &uid, 2);
    s_moby_slots[0] = (int)LOCK_SLOT;
    s_moby_classes[0] = 0xB29;
    s_moby_count = 1;
    set32(disc->map_index, R2_JOBA);
    const uint32_t nibble = disc->nibbles + (LOCK_UID >> 1) + ((uint32_t)R2_JOBA << 10);
    // Elsewhere: the game's.
    s_memory[nibble] = 0x05;
    s_memory[lock + 0x20u] = 1;
    tick(R2_OOZLA, 700);
    CHECK(s_memory[nibble] == 0x05 && s_memory[lock + 0x20u] == 1);
    // On Joba, a giver's update seen this load: solved, and back to its first update.
    tick(R2_JOBA, 701);
    seller(MOBY_BASE + 3u * 0x100u);
    tick(R2_JOBA, 701);
    CHECK(s_memory[nibble] == 0x15 && s_memory[lock + 0x20u] == 0);
    // Opened (state 8): left so; solved already: once.
    s_memory[lock + 0x20u] = 8;
    tick(R2_JOBA, 701);
    CHECK(s_memory[nibble] == 0x15 && s_memory[lock + 0x20u] == 8);
    // Mid-puzzle (state 4): solved, not put back.
    s_memory[nibble] = 0x05;
    s_memory[lock + 0x20u] = 4;
    tick(R2_JOBA, 701);
    CHECK(s_memory[nibble] == 0x15 && s_memory[lock + 0x20u] == 4);
    s_moby_count = 0;
    s_memory[nibble] = 0;
    memset(s_memory + lock, 0, 0x100);
}

/* Item puzzles win when started: an Electrolyzer board playing (class 2198, state 6) is put in its
 * win (8), an Infiltrator ball waiting for a move (class 2856, state 2) in its (5), each with its
 * last state kept as the game's moby_set_state does; one not started is left be, and with the
 * option off each is the game's. The port moves the moby array's pointer: relocated once it is
 * read; a second relocation read nothing there, and no puzzle was won. */
static void item_puzzles_won(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    const uint32_t pointer = (strcmp(disc->version, "ntsc2") == 0 ? 0x001B1ADCu : 0x001B1B5Cu) + ARRAY_MOVE;
    const uint32_t board = MOBY_BASE + 5u * 0x100u, ball = MOBY_BASE + 6u * 0x100u, idle = MOBY_BASE + 7u * 0x100u;
    const int16_t board_class = 2198, ball_class = 2856;
    for (int on = 0; on < 2; ++on) {
        s_item_puzzles_on = on;
        openrac_api api = make_api(disc->version);
        CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
        s_array_moves = 1;
        set32(pointer, MOBY_BASE);
        memcpy(s_memory + board + 0xAAu, &board_class, 2);
        memcpy(s_memory + ball + 0xAAu, &ball_class, 2);
        memcpy(s_memory + idle + 0xAAu, &board_class, 2);
        s_memory[board + 0x20u] = 6;
        s_memory[ball + 0x20u] = 2;
        s_memory[idle + 0x20u] = 1; /* not started */
        s_moby_slots[0] = 5, s_moby_slots[1] = 6, s_moby_slots[2] = 7;
        s_moby_classes[0] = board_class, s_moby_classes[1] = ball_class, s_moby_classes[2] = board_class;
        s_moby_count = 3;
        tick(R2_ENDAKO, 800 + on);
        if (on) {
            CHECK(s_memory[board + 0x20u] == 8 && s_memory[board + 0x94u] == 6);
            CHECK(s_memory[ball + 0x20u] == 5 && s_memory[ball + 0x94u] == 2);
        } else {
            CHECK(s_memory[board + 0x20u] == 6 && s_memory[ball + 0x20u] == 2);
        }
        CHECK(s_memory[idle + 0x20u] == 1);
        s_moby_count = 0;
        s_array_moves = 0;
        set32(pointer, 0);
        memset(s_memory + board, 0, 3u * 0x100u);
    }
    s_item_puzzles_on = 0;
}

/* A reward's name as the mod gives it: an item's the game's text, another's r2_reward_name's. */
static void expected_name(r2_reward r, char* out, size_t size) {
    if (r.kind == R2R_ITEM) {
        snprintf(out, size, "Item%d", r.value);
    } else {
        r2_reward_name(r, out, size);
    }
}

/* The vendors, the NPCs' sales and the spaceship challenges name the seed's rewards. */
static void reward_texts(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    s_megacorp = s_challenges = s_coords = s_races = s_arenas = 1;
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
    int32_t (*text)(int32_t) = (int32_t (*)(int32_t))hook_named("rac2.text.by_id");
    CHECK(text != NULL);
    if (text == NULL || s_frame == NULL) {
        s_megacorp = s_challenges = s_races = s_arenas = 0;
        return;
    }
    r2_plan plan;
    plan_of(&plan);
    // Each item's record: its name and description.
    for (int item = 1; item < R2_ITEM_COUNT; ++item) {
        s_memory[disc->subid + (uint32_t)item] = (uint8_t)item;
        set32(disc->weapon_table + (uint32_t)item * 0xE0u + 0x08u, 0x1000u + (uint32_t)item);
        const int16_t desc = (int16_t)(0x2000 + item);
        memcpy(s_memory + disc->weapon_table + (uint32_t)item * 0xE0u + 0x46u, &desc, 2);
    }
    char want[96], line[128];

    // An NPC's sale (Barlow's inventor): its prompt names the reward, in the game's words.
    tick(R2_BARLOW, 500);
    const int seller = give_place(R2_THERMANATOR);
    CHECK(seller >= 0 && plan.shuffled[seller]);
    void (*inventor)(uint32_t) = (void (*)(uint32_t))hook_named("rac2.moby.thermanator_seller.update");
    if (seller >= 0 && inventor != NULL && plan.shuffled[seller]
        && !(plan.reward[seller].kind == R2R_ITEM && plan.reward[seller].value == R2_THERMANATOR)) {
        expected_name(plan.reward[seller], want, sizeof want);
        snprintf(line, sizeof line, "Buy the %s for %%d bolts?", want);
        s_memory[OWNED + R2_THERMANATOR] = 0;
        s_memory[MOBY_BASE + INVENTOR_SLOT * 0x100u + 0x20u] = 2; /* for sale, not buying */
        inventor(MOBY_BASE + INVENTOR_SLOT * 0x100u);
        CHECK(strcmp(s_prompt_seen, line) == 0);
        // Outside its update the item is the game's.
        CHECK(strcmp(text_at(text(PROMPT_TEXT)), "Buy the Item39 for %d bolts?") == 0);
    }

    // The vendor: the slot under the cursor is named as its reward, its description the reward's.
    tick(R2_ENDAKO, 501);
    for (int level = 0; level < 32; ++level) {
        s_memory[disc->map + (uint32_t)level] = level == R2_ENDAKO;
    }
    set32(disc->screen, 5);
    ((void (*)(int32_t))hook_named("rac2.vendor.build_list"))(0);
    set32(disc->vendor + 0x80u, 0);
    int32_t row[6];
    memcpy(row, s_memory + disc->vendor + 0x140u, sizeof row);
    const int slot = location_of(R2K_MEGACORP, row[0]);
    CHECK(slot >= 0 && plan.shuffled[slot]); /* Randomize Megacorp Vendor: its slots shuffled */
    if (slot >= 0 && plan.shuffled[slot]) {
        expected_name(plan.reward[slot], want, sizeof want);
        CHECK(strcmp(text_at(text(0x1000 + row[0])), want) == 0);
        if (plan.reward[slot].kind == R2R_ITEM) {
            snprintf(want, sizeof want, "Desc%d", plan.reward[slot].value);
        }
        CHECK(strcmp(text_at(text(0x2000 + row[0])), want) == 0);
    }
    // Off the vendor's screen the slot's weapon is named as the game names it.
    set32(disc->screen, 0);
    snprintf(want, sizeof want, "Item%d", row[0]);
    CHECK(strcmp(text_at(text(0x1000 + row[0])), want) == 0);

    // A spaceship challenge: its reward line, after its title, names its place's reward.
    static const struct { const char* version; int title, line; } k_menu[] = {
        {"ntsc", 0x2FD8, 0x2FE0}, {"pal", 0xEFC, 0xF04}, {"ntsc2", 0x2E6E, 0x2E76}};
    tick(5, 502);
    int feltzin = -1;
    for (size_t i = 0; i < r2_location_count; ++i) {
        if (r2_locations[i].kind == R2K_CHALLENGE && r2_locations[i].key == 0) {
            feltzin = (int)i;
        }
    }
    for (size_t k = 0; k < 3; ++k) {
        if (strcmp(k_menu[k].version, disc->version) != 0 || feltzin < 0) {
            continue;
        }
        text(k_menu[k].title);
        CHECK(plan.shuffled[feltzin]); /* Extra spaceship challenge locations: shuffled */
        if (plan.shuffled[feltzin]) {
            expected_name(plan.reward[feltzin], want, sizeof want);
            snprintf(line, sizeof line, "Reward: %s", want);
            CHECK(strcmp(text_at(text(k_menu[k].line)), line) == 0);
        } else {
            CHECK(strcmp(text_at(text(k_menu[k].line)), "Reward: %d bolts") == 0);
        }
    }
    // The first challenge: its menu draws no reward line before its first win, so its description
    // ends with the reward of its place (Feltzin's: Notak's coordinates), in two slots for its length.
    static const struct { const char* version; int story; } k_story[] = {
        {"ntsc", 0x2FDB}, {"pal", 0xEFF}, {"ntsc2", 0x2E71}};
    for (size_t k = 0; k < 3; ++k) {
        const int place = location_of(R2K_COORD, 6);
        if (strcmp(k_story[k].version, disc->version) != 0 || place < 0) {
            continue;
        }
        CHECK(plan.shuffled[place]);
        char story[256];
        expected_name(plan.reward[place], want, sizeof want);
        snprintf(story, sizeof story, "Story%0*d Reward: %s", 110, 0, want);
        CHECK(strlen(story) >= 96);
        const int32_t at = text(k_story[k].story);
        CHECK(strcmp(text_at(at), story) == 0);
        // The mod's next texts do not land on its second half.
        text(k_menu[k].title);
        text(k_menu[k].line);
        CHECK(strcmp(text_at(at), story) == 0);
        // With the level's glyph table (NTSC: Feltzin's at 0x2A2DB0, each glyph's 4th byte its
        // advance), the reward is on a line of its own: the menu's box (280 wide from x 117) wraps
        // only words, and breaks at a control byte past its right edge, so the description's last
        // line is filled with spaces, then 0x01. Here a glyph is 10 wide, a digit 0: the description
        // ends at x 167, and 24 spaces take it past 397.
        if (strcmp(disc->version, "ntsc") == 0) {
            const uint32_t glyphs = 0x002A2DB0u;
            for (int c = 0; c < 256; ++c) {
                s_memory[glyphs + (uint32_t)c * 4u + 3u] = (uint8_t)(c >= '0' && c <= '9' ? 0 : 10);
            }
            char padded[256];
            snprintf(padded, sizeof padded, "Story%0*d%24s\x01" "Reward: %s", 110, 0, "", want);
            CHECK(strcmp(text_at(text(k_story[k].story)), padded) == 0);
            memset(s_memory + glyphs, 0, 1024);
        }
    }
    // The ship's map's list: a planet whose coordinates are had and whose byte is on (the mod's map
    // upkeep turned it on before the game's unlock, which then appends nothing) is listed by the next
    // tick, and a planet listed twice keeps its first place. The place: one whose scene gives a
    // planet's coordinates and whose reward is coordinates too, not one the checks below use.
    {
        int place = -1;
        for (size_t i = 0; i < r2_location_count && place < 0; ++i) {
            const r2_location* l = &r2_locations[i];
            const int v = plan.reward[i].value;
            if (l->kind == R2K_COORD && plan.shuffled[i] && plan.reward[i].kind == R2R_COORD && v > 0
                && v < 0x15 && v != 5 && !(plan.start_planets & R2_PLANET(v)) && l->key != 5
                && l->key != R2_JOBA && l->key != R2_BARLOW && l->key != 10 && l->key != 7 && l->key != 6) {
                place = (int)i;
            }
        }
        CHECK(place >= 0);
        if (place >= 0) {
            const int planet = plan.reward[place].value;
            for (uint32_t k = 0; k < 28; ++k) {
                set32(disc->map_order + k * 4u, 0);
            }
            // Maktar Nebula (a starting planet of this seed, put back on the map after Oozla's hold)
            // is listed already.
            s_memory[disc->map + (uint32_t)R2_MAKTAR] = 1;
            set32(disc->map_order, R2_SHIP_SHACK);
            set32(disc->map_order + 4u, R2_MAKTAR);
            set32(disc->map_order + 8u, 5);
            set32(disc->map_order + 12u, R2_SHIP_SHACK);
            s_memory[disc->map + (uint32_t)planet] = 1;
            tick(5, 503);
            CHECK(get32(disc->map_order) == R2_SHIP_SHACK && get32(disc->map_order + 8u) == 5);
            CHECK(get32(disc->map_order + 12u) == 0); /* the duplicate dropped; the planet not had yet */
            ((void (*)(int32_t))hook_named("rac2.planet.unlock"))(r2_locations[place].key); /* its scene */
            s_memory[disc->map + (uint32_t)planet] = 1;
            tick(5, 504);
            CHECK(get32(disc->map_order + 12u) == (uint32_t)planet && get32(disc->map_order + 16u) == 0);
            tick(5, 505);
            CHECK(get32(disc->map_order + 12u) == (uint32_t)planet && get32(disc->map_order + 16u) == 0);
        }
    }
    // Grelbin's Mystic: the reward of his part's place for the moonstones, in colour; elsewhere the game's.
    {
        const int mystic = strcmp(disc->version, "ntsc") == 0 ? 0x27DE : 0x1330;
        const int place = location_of(R2K_PART, 2);
        CHECK(place >= 0 && plan.shuffled[place]);
        tick(19, 590u);
        expected_name(plan.reward[place], want, sizeof want);
        if (plan.reward[place].kind != R2R_ITEM && want[0] == 'A' && want[1] == ' ') {
            want[0] = 'a';
        }
        snprintf(line, sizeof line, "You need 16 \x0cMoonstones\x08 for \x0c%s\x08.", want);
        CHECK(strcmp(text_at(text(mystic)), line) == 0);
        snprintf(line, sizeof line, "\x12 Trade 16 \x0cMoonstones\x08 for \x0c%s\x08.", want);
        CHECK(strcmp(text_at(text(mystic + 1)), line) == 0);
        tick(R2_OOZLA, 591u);
        CHECK(strcmp(text_at(text(mystic)), "You need 16 \x0cMoonstones\x08 for the \x0cHypnomatic\x08 part.") == 0);
    }
    // The Giant Clank pads and Maktar's portal to the Jamming Array: their notice, then the reward.
    static const struct { const char* version; int dobbo, damosel, portal, race; uint32_t race_index; int terminal, bots, telescreen; uint32_t race_joba, unknown_joba; int arena_prize; uint32_t arena_times; } k_ids[] = {
        {"ntsc", 0x27C6, 0x27ED, 0x27B0, 0x2F7D, 0x001B0904u, 0x27D2, 0x27CF, 0x27D8, 0x001B0894u, 0x001B08E0u, 0x2F44, 0x001B1328u},
        {"pal", 0x1318, 0x133F, 0x1302, 0xEA2, 0x001B0934u, 0x1324, 0x1321, 0x132A, 0x001B08C4u, 0x001B0910u, 0xE69, 0x001B1398u},
        {"ntsc2", 0x1318, 0x133F, 0x1302, 0x2E13, 0x001B08B4u, 0x1324, 0x1321, 0x132A, 0x001B0844u, 0x001B0890u, 0x2DDA, 0x001B1328u}};
    for (size_t k = 0; k < 3; ++k) {
        if (strcmp(k_ids[k].version, disc->version) != 0) {
            continue;
        }
        static const struct { int level, notice_index, kind, key; } k_notices[] = {
            {9, 0, R2K_COORD, 11}, {18, 1, R2K_GIVE, R2_MAPPER}, {2, 2, R2K_COORD, 4}, {9, 3, R2K_COORD, 10},
            {6, 4, R2K_COORD, 7}, {17, 5, R2K_COORD, 18}};
        for (size_t n = 0; n < 6; ++n) {
            const int id = k_notices[n].notice_index == 0   ? k_ids[k].dobbo
                           : k_notices[n].notice_index == 1 ? k_ids[k].damosel
                           : k_notices[n].notice_index == 2 ? k_ids[k].portal
                           : k_notices[n].notice_index == 3 ? k_ids[k].terminal
                           : k_notices[n].notice_index == 4 ? k_ids[k].bots
                                                            : k_ids[k].telescreen;
            tick(k_notices[n].level, 600u + (uint32_t)n);
            const int place = location_of(k_notices[n].kind, k_notices[n].key);
            CHECK(place >= 0 && plan.shuffled[place]);
            if (place >= 0 && k_notices[n].notice_index >= 4) {
                // Notak's worker bots and Smolg's seller: the reward in place of their "transmission".
                const char* end = k_notices[n].notice_index == 4 ? "." : "";
                expected_name(plan.reward[place], want, sizeof want);
                if (plan.reward[place].kind != R2R_ITEM && want[0] == 'A'
                    && (want[1] == ' ' || (want[1] == 'n' && want[2] == ' '))) {
                    want[0] = 'a'; /* "a bolt pack", "an OmniWrench Upgrade" */
                }
                snprintf(line, sizeof line, "\x12 Buy %s for %%d bolts%s", want, end);
                CHECK(strcmp(text_at(text(id)), line) == 0);
                snprintf(line, sizeof line, "You need %%d bolts for %s%s", want, end);
                CHECK(strcmp(text_at(text(id - 1)), line) == 0);
            } else if (place >= 0) {
                expected_name(plan.reward[place], want, sizeof want);
                const size_t named = strlen(want);
                if (k_notices[n].notice_index == 2) {
                    // The portal's notice is too long with a reward after it: without "Thugs-4-Less ".
                    snprintf(line, sizeof line, "Sabotage the Thugs-4-Less Jamming Array: %s", want);
                    if (strlen(line) > 48) {
                        snprintf(line, sizeof line, "Sabotage the Jamming Array: %s", want);
                    }
                } else if (k_notices[n].notice_index == 1) {
                    // Damosel's, longer still: cut at a word, the reward whole.
                    const char* notice = "Defeat the Thug Mothership above Damosel with Giant Clank";
                    size_t cut = 0;
                    for (size_t c = 0; c + named + 2 < 48 && notice[c]; ++c) {
                        if (notice[c] == ' ') {
                            cut = c;
                        }
                    }
                    snprintf(line, sizeof line, "%.*s: %s", (int)cut, notice, want);
                } else {
                    snprintf(line, sizeof line, "T%X: %s", (unsigned)id, want);
                }
                CHECK(strcmp(text_at(text(id)), line) == 0);
                CHECK(strlen(text_at(text(id))) <= 48);
            }
            if (k_notices[n].notice_index >= 4) {
                tick(R2_OOZLA, 610u + (uint32_t)n);
                CHECK(strcmp(text_at(text(id)), k_notices[n].notice_index == 4 ? "\x12 Buy transmission for %d bolts."
                                                    : "\x12 Buy telescreen transmission for %d bolts") == 0);
                continue;
            }
            // The same notice elsewhere is the game's.
            tick(R2_OOZLA, 610u + (uint32_t)n);
            snprintf(line, sizeof line, "T%X", (unsigned)id);
            if (k_notices[n].notice_index == 1 || k_notices[n].notice_index == 2) {
                snprintf(line, sizeof line, "%s", k_notices[n].notice_index == 2 ? "Sabotage the Thugs-4-Less Jamming Array"
                                                    : "Defeat the Thug Mothership above Damosel with Giant Clank");
            }
            CHECK(strcmp(text_at(text(id)), line) == 0);
        }
        // The NPCs who sell an item: their prompts with the reward after them; the Todano trade (the
        // game's) as it is.
        static const struct { const char* version; int shady, hypnotist, plumber, trader, footer; } k_npc[] = {
            {"ntsc", 0x27BC, 0x27DA, 0x27D6, 0x27D4, 0x2F3F}, {"pal", 0x130E, 0x132C, 0x1328, 0x1326, 0xE64},
            {"ntsc2", 0x130E, 0x132C, 0x1328, 0x1326, 0x2DD5}};
        for (size_t v = 0; v < 3; ++v) {
            if (strcmp(k_npc[v].version, disc->version) != 0) {
                continue;
            }
            static const struct { int level, which, kind, key; } k_sellers[] = {
                {11, 0, R2K_GIVE, R2_LEVITATOR}, {18, 1, R2K_GIVE, R2_HYPNOMATIC}, {14, 2, R2K_DIRECT, R2_QWARK_STATUETTE}};
            for (size_t n = 0; n < 3; ++n) {
                const int id = k_sellers[n].which == 0 ? k_npc[v].shady
                               : k_sellers[n].which == 1 ? k_npc[v].hypnotist : k_npc[v].plumber;
                tick(k_sellers[n].level, 630u + (uint32_t)n);
                const int place = location_of(k_sellers[n].kind, k_sellers[n].key);
                CHECK(place >= 0 && plan.shuffled[place]);
                if (place >= 0 && k_sellers[n].which == 2) {
                    // The plumber: the reward in place of his "Captain Qwark action figure".
                    expected_name(plan.reward[place], want, sizeof want);
                    if (plan.reward[place].kind != R2R_ITEM && want[0] == 'A' && want[1] == ' ') {
                        want[0] = 'a';
                    }
                    snprintf(line, sizeof line, "\x12 Buy %s for %%d bolts.", want);
                    CHECK(strcmp(text_at(text(id)), line) == 0);
                    snprintf(line, sizeof line, "You need %%d bolts for %s.", want);
                    CHECK(strcmp(text_at(text(id - 1)), line) == 0);
                    tick(R2_OOZLA, 650u + (uint32_t)n);
                    CHECK(strcmp(text_at(text(id)), "\x12 Buy Captain Qwark action figure for %d bolts.") == 0);
                } else if (place >= 0) {
                    expected_name(plan.reward[place], want, sizeof want);
                    snprintf(line, sizeof line, "T%X: %s", (unsigned)id, want);
                    CHECK(strcmp(text_at(text(id)), line) == 0);
                }
            }
            // A prompt naming its item in colour names the reward there; the Hypnotist's count of parts
            // keeps its item and has the reward after it.
            static const struct { const char* version; int buy, parts; } k_colour[] = {
                {"ntsc", 0x27BB, 0x27D9}, {"pal", 0x130D, 0x132B}, {"ntsc2", 0x130D, 0x132B}};
            if (strcmp(k_colour[v].version, disc->version) == 0) {
                const int shady = location_of(R2K_GIVE, R2_LEVITATOR);
                const int hypno = location_of(R2K_GIVE, R2_HYPNOMATIC);
                if (shady >= 0 && hypno >= 0) {
                    tick(11, 641);
                    expected_name(plan.reward[shady], want, sizeof want);
                    if (plan.reward[shady].kind != R2R_ITEM && want[0] == 'A' && want[1] == ' ') {
                        want[0] = 'a';
                    }
                    snprintf(line, sizeof line, "\x12 Buy \x0c%s\x08 for %%d bolts", want);
                    CHECK(strcmp(text_at(text(k_colour[v].buy)), line) == 0);
                    tick(18, 642);
                    expected_name(plan.reward[hypno], want, sizeof want);
                    if (plan.reward[hypno].kind != R2R_ITEM && want[0] == 'A' && want[1] == ' ') {
                        want[0] = 'a';
                    }
                    snprintf(line, sizeof line, "You need %%d more parts for \x0c%s\x08.", want);
                    CHECK(strcmp(text_at(text(k_colour[v].parts)), line) == 0);
                }
            }
            // The arenas' "You have earned the Gravity Boots", at the win (the place had by then):
            // the place's reward, the game's article for an item, the reward's own else.
            static const struct { const char* version; int won[3]; } k_won[] = {
                {"ntsc", {0x2F46, 0x2F96, 0x2F97}},
                {"pal", {0xE6B, 0xEBB, 0xEBC}},
                {"ntsc2", {0x2DDC, 0x2E2C, 0x2E2D}}};
            if (strcmp(k_won[v].version, disc->version) == 0) {
                static const int k_won_item[3] = {R2_ELECTROLYZER, R2_GRAVITY_BOOTS, R2_INFILTRATOR};
                static const int k_won_level[3] = {R2_MAKTAR, R2_JOBA, R2_JOBA};
                int other = 0; /* places whose reward isn't their own item: the swap seen */
                for (int k = 0; k < 3; ++k) {
                    const int place = location_of(R2K_GIVE, k_won_item[k]);
                    CHECK(place >= 0 && plan.shuffled[place]);
                    if (place < 0) {
                        continue;
                    }
                    other += !(plan.reward[place].kind == R2R_ITEM && plan.reward[place].value == k_won_item[k]);
                    tick(k_won_level[k], 643 + k);
                    expected_name(plan.reward[place], want, sizeof want);
                    if (plan.reward[place].kind != R2R_ITEM && want[0] == 'A' && want[1] == ' ') {
                        want[0] = 'a';
                    }
                    snprintf(line, sizeof line, "You have earned %s\x0c%s\x08",
                             plan.reward[place].kind == R2R_ITEM ? "the " : "", want);
                    CHECK(strcmp(text_at(text(k_won[v].won[k])), line) == 0);
                    tick(R2_OOZLA, 646 + k); /* elsewhere, the game's */
                    snprintf(line, sizeof line, "You have earned the \x0cItem%d\x08", k_won_item[k]);
                    CHECK(strcmp(text_at(text(k_won[v].won[k])), line) == 0);
                }
                CHECK(other > 0);
            }
            tick(12, 640);
            const int trade = location_of(R2K_GIVE, R2_ARMOR_MAGNETIZER);
            CHECK(trade >= 0 && plan.shuffled[trade]); /* Todano's trade: a place now */
            if (trade >= 0) {
                expected_name(plan.reward[trade], want, sizeof want);
                snprintf(line, sizeof line, "T%X: %s", (unsigned)k_npc[v].trader, want);
                CHECK(strcmp(text_at(text(k_npc[v].trader)), line) == 0);
            }
            // An arena's challenge menu on screen (its footer): a title naming the Electrolyzer names
            // its place's reward; with no menu on screen, the game's title.
            tick(R2_MAKTAR, 641);
            const int arena = location_of(R2K_GIVE, R2_ELECTROLYZER);
            CHECK(arena >= 0 && plan.shuffled[arena]);
            snprintf(line, sizeof line, "Win the Item%d", R2_ELECTROLYZER);
            CHECK(strcmp(text_at(text(0x3000)), line) == 0);
            text(k_npc[v].footer);
            if (arena >= 0) {
                expected_name(plan.reward[arena], want, sizeof want);
                snprintf(line, sizeof line, "Win the %s", want);
                CHECK(strcmp(text_at(text(0x3000)), line) == 0);
            }
        }
        // Todano's trade: its place had and its reward given, the Qwark Statuette kept, and the trader
        // shown his magnetizer given (he is gone) once his place is had.
        void (*trader)(uint32_t) = (void (*)(uint32_t))hook_named("rac2.moby.todano_trader.update");
        const int trade_place = location_of(R2K_GIVE, R2_ARMOR_MAGNETIZER);
        CHECK(trader != NULL && trade_place >= 0);
        if (trader != NULL && trade_place >= 0) {
            tick(12, 660);
            s_memory[OWNED + R2_QWARK_STATUETTE] = 1;
            s_memory[OWNED + R2_ARMOR_MAGNETIZER] = 0;
            trader(0x1000);
            CHECK(s_trader_saw == 0 && !marked(trade_place));
            s_trade = 1;
            trader(0x1000);
            CHECK(marked(trade_place) && s_memory[OWNED + R2_QWARK_STATUETTE] == 1);
            const r2_reward tr = plan.reward[trade_place];
            CHECK(s_memory[OWNED + R2_ARMOR_MAGNETIZER] == (tr.kind == R2R_ITEM && tr.value == R2_ARMOR_MAGNETIZER));
            trader(0x1000);
            CHECK(s_trader_saw == 1);
            s_memory[OWNED + R2_QWARK_STATUETTE] = 0;
        }
        // The plumber's purchase: his place had and its reward given, the statuette the player's own
        // (shown had while he runs, so at a level's start he is gone once bought).
        void (*plumber)(int32_t) = (void (*)(int32_t))hook_named("rac2.moby.prison_plumber.update");
        const int seller_place = location_of(R2K_DIRECT, R2_QWARK_STATUETTE);
        CHECK(plumber != NULL && seller_place >= 0);
        if (plumber != NULL && seller_place >= 0) {
            tick(R2_ARANOS_PRISON, 650);
            s_memory[OWNED + R2_QWARK_STATUETTE] = 0;
            plumber(0x1000);
            CHECK(s_plumber_saw == 0 && !marked(seller_place));
            s_plumber_buy = 1;
            plumber(0x1000);
            CHECK(marked(seller_place));
            const r2_reward pr = plan.reward[seller_place];
            CHECK(s_memory[OWNED + R2_QWARK_STATUETTE] == (pr.kind == R2R_ITEM && pr.value == R2_QWARK_STATUETTE));
            plumber(0x1000);
            CHECK(s_plumber_saw == 1); /* bought: he shows it sold */
        }

        // The first hoverbike race on Joba (its own race index): its reward alone, the game's " ?" (a
        // prize of no bolts) cut while the line is drawn and back the next tick; another race: the game's.
        tick(11, 620);
        const int race = location_of(R2K_GIVE, R2_CHARGE_BOOTS);
        CHECK(race >= 0 && plan.shuffled[race]);
        char* unknown = (char*)s_memory + k_ids[k].unknown_joba;
        memcpy(unknown, "%s ?", 5);
        /* The formats with bolts, Joba's and Barlow's, and Barlow's own "%s ?". */
        char* bolts_joba = (char*)s_memory + k_ids[k].race_joba + 0x3Cu;
        char* bolts_barlow = (char*)s_memory + k_ids[k].race_index + 0x3Cu;
        CHECK(k_ids[k].unknown_joba == k_ids[k].race_joba + 0x4Cu);
        memcpy(bolts_joba, "%s %d %s", 9);
        memcpy(bolts_barlow, "%s %d %s", 9);
        set32(k_ids[k].race_index, 1); /* Barlow's: not Joba's */
        set32(k_ids[k].race_joba, 0);
        snprintf(line, sizeof line, "T%X", (unsigned)k_ids[k].race);
        if (race >= 0) {
            expected_name(plan.reward[race], want, sizeof want);
            char named[128];
            snprintf(named, sizeof named, "T%X %s", (unsigned)k_ids[k].race, want);
            CHECK(strcmp(text_at(text(k_ids[k].race)), named) == 0);
            CHECK(strcmp(unknown, "%s") == 0);
            tick(11, 620);
            CHECK(strcmp(unknown, "%s ?") == 0);
        }
        // Joba's second race (Extra Hoverbike Race Locations): its reward, the bolts it pays cut while
        // the line is drawn and back the next tick; past the fifth: the game's.
        set32(k_ids[k].race_joba, 1);
        const int joba2 = location_of(R2K_RACE, 4);
        CHECK(joba2 >= 0 && plan.shuffled[joba2]);
        if (joba2 >= 0) {
            expected_name(plan.reward[joba2], want, sizeof want);
            char named[128];
            snprintf(named, sizeof named, "T%X %s", (unsigned)k_ids[k].race, want);
            CHECK(strcmp(text_at(text(k_ids[k].race)), named) == 0 && strcmp(bolts_joba, "%s") == 0);
            CHECK(strcmp(bolts_barlow, "%s %d %s") == 0);
            tick(11, 620);
            CHECK(strcmp(bolts_joba, "%s %d %s") == 0 && strcmp(unknown, "%s ?") == 0);
        }
        set32(k_ids[k].race_joba, 5);
        CHECK(strcmp(text_at(text(k_ids[k].race)), line) == 0 && strcmp(unknown, "%s ?") == 0);
        CHECK(strcmp(bolts_joba, "%s %d %s") == 0);
        // Barlow's first race (its Transmission's place): the reward, the bolts it pays cut.
        tick(R2_BARLOW, 621);
        set32(k_ids[k].race_index, 0);
        const int transmission = location_of(R2K_COORD, R2_FELTZIN);
        if (transmission >= 0 && plan.shuffled[transmission]) {
            expected_name(plan.reward[transmission], want, sizeof want);
            char named[128];
            snprintf(named, sizeof named, "T%X %s", (unsigned)k_ids[k].race, want);
            CHECK(strcmp(text_at(text(k_ids[k].race)), named) == 0 && strcmp(bolts_barlow, "%s") == 0);
            text(1); /* the bolts' word, before the menu makes the line */
            CHECK(strcmp(bolts_barlow, "%s") == 0);
            tick(R2_BARLOW, 621);
            CHECK(strcmp(bolts_barlow, "%s %d %s") == 0);
        }
        // Maktar's arena (Extra Arena Challenge Locations): the menu fetches "Prize:" (the footer + 5)
        // and the bolts' word, asks its challenge's prize (rac2.arena.prize), then, for a win count that
        // is not 0, "Times won" (the footer - 1): challenge 2 (the Chainblade's, its win count the
        // story's 50), its reward in that box, the count 1 until then, the line's format cut until the
        // next text. The prize's own line stays the game's.
        {
            int32_t (*prize)(int32_t) = (int32_t (*)(int32_t))hook_named("rac2.arena.prize");
            CHECK(prize != NULL);
            const int word = k_ids[k].arena_prize;
            const int chain = location_of(R2K_ARENA, 50);
            CHECK(chain >= 0 && plan.shuffled[chain]);
            tick(R2_MAKTAR, 622);
            char prize_word[16], times_word[16];
            snprintf(prize_word, sizeof prize_word, "T%X", (unsigned)word);
            snprintf(times_word, sizeof times_word, "T%X", (unsigned)word - 6u);
            if (prize != NULL && chain >= 0) {
                expected_name(plan.reward[chain], want, sizeof want);
                want[16] = '\0'; /* as much as the box has room for */
                char* times = (char*)s_memory + k_ids[k].arena_times;
                uint8_t* won = &s_memory[disc->progress + 50u];
                memcpy(times, "%s %d", 6);
                *won = 0;
                CHECK(strcmp(text_at(text(word)), prize_word) == 0);
                text(1);
                CHECK(prize(2) == 1002 && *won == 1 && strcmp(times, "%s %d") == 0);
                CHECK(strcmp(text_at(text(word - 6)), want) == 0 && *won == 0 && strcmp(times, "%s") == 0);
                text(1);
                CHECK(strcmp(times, "%s %d") == 0);
                CHECK(prize(2) == 1002 && *won == 0); /* asked at a win: the count is the game's */
                text(word);
                text(1);
                CHECK(prize(2) == 1002 && *won == 1);
                tick(R2_MAKTAR, 622); /* no box drawn */
                CHECK(*won == 0 && strcmp(text_at(text(word - 6)), times_word) == 0);
                text(word);
                text(1);
                CHECK(prize(0) == 1000 && strcmp(text_at(text(word - 6)), times_word) == 0); /* the story's */
                *won = 1; /* won: the game's boxes */
                CHECK(strcmp(text_at(text(word)), prize_word) == 0);
                text(1);
                CHECK(prize(2) == 1002 && *won == 1);
                CHECK(strcmp(text_at(text(word - 6)), times_word) == 0 && strcmp(times, "%s %d") == 0);
                *won = 0;
            }
            tick(R2_BARLOW, 623); /* back to Barlow's races */
        }
        // Barlow's fifth race: its reward, its bolts cut; won, the game's line, its bolts there.
        set32(k_ids[k].race_index, 4);
        const int barlow5 = location_of(R2K_RACE, 3);
        CHECK(barlow5 >= 0 && plan.shuffled[barlow5]);
        if (barlow5 >= 0) {
            expected_name(plan.reward[barlow5], want, sizeof want);
            char named[128];
            snprintf(named, sizeof named, "T%X %s", (unsigned)k_ids[k].race, want);
            CHECK(strcmp(text_at(text(k_ids[k].race)), named) == 0);
            tick(R2_BARLOW, 623);
            s_memory[disc->progress + 0x4Du + 4u] = 1;
            CHECK(strcmp(text_at(text(k_ids[k].race)), line) == 0 && strcmp(bolts_barlow, "%s %d %s") == 0);
            s_memory[disc->progress + 0x4Du + 4u] = 0;
        }
        set32(k_ids[k].race_index, 0);
        set32(k_ids[k].race_joba, 0);
        memset(unknown, 0, 5);
        memset(bolts_joba, 0, 9);
        memset(bolts_barlow, 0, 9);
    }

    // A coordinates place's notice ("Downloading coordinates to X", 0x11EF + the planet), its place
    // had as its scene unlocks the planet: the reward got, as the game says a thing got, or the
    // reward planet's own notice for coordinates. On another level: the game's.
    void (*unlock)(int32_t) = (void (*)(int32_t))hook_named("rac2.planet.unlock");
    int coord_items = 0, coord_coords = 0, coord_wrench = 0;
    for (size_t i = 0; unlock != NULL && i < r2_location_count; ++i) {
        const r2_location* l = &r2_locations[i];
        if (l->kind != R2K_COORD || !plan.shuffled[i] || l->key < 1 || l->key > 20 || l->key == l->level) {
            continue;
        }
        const r2_reward r = plan.reward[i];
        if (r.kind == R2R_COORD && r.value == l->key) {
            continue;
        }
        const int32_t notice = 0x11EF + l->key;
        tick(l->level, 640 + (uint32_t)i);
        s_status.level = l->level;
        unlock(l->key);
        if (r.kind == R2R_COORD && r.value >= 1 && r.value <= 20) {
            snprintf(line, sizeof line, "T%X", (unsigned)(0x11EF + r.value));
            ++coord_coords;
        } else if (r.kind == R2R_WRENCH) {
            snprintf(line, sizeof line, "Your wrench has been upgraded!"); /* the game's words for it */
            ++coord_wrench;
        } else {
            expected_name(r, want, sizeof want);
            if (r.kind != R2R_ITEM && (strncmp(want, "A ", 2) == 0 || strncmp(want, "An ", 3) == 0)) {
                want[0] = 'a';
            }
            snprintf(line, sizeof line, "You got %s\x0c%s\x08!", r.kind == R2R_ITEM ? "the " : "", want);
            ++coord_items;
        }
        CHECK(strcmp(text_at(text(notice)), line) == 0);
        tick(l->level == R2_OOZLA ? R2_BARLOW : R2_OOZLA, 700 + (uint32_t)i);
        snprintf(line, sizeof line, "T%X", (unsigned)notice);
        CHECK(strcmp(text_at(text(notice)), line) == 0); /* elsewhere: the game's */
    }
    CHECK(coord_items > 0);
    (void)coord_wrench;

    // A boost got whose reward is coordinates: the game's notice for that planet, not "You got".
    for (size_t i = 0; i < r2_location_count; ++i) {
        const r2_reward r = plan.reward[i];
        if (r2_locations[i].kind != R2K_NANOTECH || !plan.shuffled[i] || r.kind != R2R_COORD || r.value < 1
            || r.value > 20 || s_memory[disc->nanotech + r2_locations[i].key]) {
            continue;
        }
        tick(r2_locations[i].level, 760 + (uint32_t)i);
        s_memory[disc->nanotech + r2_locations[i].key] = 1;
        snprintf(line, sizeof line, "T%X", (unsigned)(0x11EF + r.value));
        CHECK(strcmp(text_at(text(0x124A)), line) == 0);
        ++coord_coords;
        break;
    }
    printf("coordinates notices: %d items, %d coordinates\n", coord_items, coord_coords);

    // Show what places give off: no text hook taken, every text the game's.
    s_show_rewards = 0;
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && hook_named("rac2.text.by_id") == NULL);
    s_show_rewards = 1;
    s_megacorp = s_challenges = s_coords = s_races = s_arenas = 0;
}

/* The race's menu (NTSC, Feltzin's): its reward line is drawn as the box's 7th line, at its bottom,
 * and "All Rings: X" fell out of the box. Its place and its platinum bolt's not won, both lines end
 * its description as its lines 6 and 7, and its reward line is empty. Here a glyph is 8 wide: a
 * line's spaces take it past 397, then 0x01. */
static void race_menu_lines(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    if (strcmp(disc->version, "ntsc") != 0) {
        return;
    }
    s_disc = disc;
    s_challenges = s_platinum = 1;
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
    int32_t (*text)(int32_t) = (int32_t (*)(int32_t))hook_named("rac2.text.by_id");
    CHECK(text != NULL);
    r2_plan plan;
    plan_of(&plan);
    const int race = location_of(R2K_CHALLENGE, 2), bolt = location_of(R2K_PLATINUM, 20);
    CHECK(race >= 0 && bolt >= 0 && plan.shuffled[race] && plan.shuffled[bolt]);
    if (text != NULL && s_frame != NULL && race >= 0 && bolt >= 0 && plan.shuffled[race] && plan.shuffled[bolt]) {
        tick(5, 600);
        const uint32_t glyphs = 0x002A2DB0u;
        for (int c = 0; c < 256; ++c) {
            s_memory[glyphs + (uint32_t)c * 4u + 3u] = 8;
        }
        /* the names as the mod gives them (no weapon records here): the layout is what is checked */
        text(0x2FDA); /* the race's title: its menu */
        const char* got = text_at(text(0x2FDF));
        const char* at_reward = strstr(got, "Reward: ");
        const char* at_rings = strstr(got, "All Rings: ");
        CHECK(at_reward != NULL && at_rings != NULL && at_reward < at_rings);
        if (at_reward == NULL || at_rings == NULL || at_reward > at_rings) {
            s_challenges = s_platinum = 0;
            return;
        }
        char reward[64], rings[64], lines[512];
        size_t name_end = (size_t)(at_rings - at_reward);
        while (name_end > 0 && (at_reward[name_end - 1] == ' ' || at_reward[name_end - 1] == 0x01)) {
            --name_end;
        }
        snprintf(reward, sizeof reward, "%.*s", (int)name_end, at_reward);
        snprintf(rings, sizeof rings, "%s", at_rings);
        const char* parts[8] = {"Race", "", "", "", "", "", reward, rings};
        size_t n = 0;
        for (int k = 0; k < 8; ++k) {
            n += (size_t)snprintf(lines + n, sizeof lines - n, "%s", parts[k]);
            if (k < 7) {
                int x = 117 + 8 * (int)strlen(parts[k]);
                while (x <= 397) {
                    lines[n++] = ' ';
                    x += 8;
                }
                lines[n++] = 0x01;
                lines[n] = '\0';
            }
        }
        CHECK(strcmp(got, lines) == 0);
        CHECK(strcmp(text_at(text(0x2FE0)), "") == 0);
        /* The race won, not its platinum bolt: "All Rings: X" on line 6, over the game's reward line. */
        uint8_t* won = &s_memory[disc->challenges + 3u];
        const uint8_t kept = *won;
        *won = 1;
        char* cut = strstr(lines, "Reward: ");
        CHECK(cut != NULL);
        if (cut != NULL) {
            snprintf(cut, sizeof lines - (size_t)(cut - lines), "%s", rings);
        }
        text(0x2FDA);
        CHECK(strcmp(text_at(text(0x2FDF)), lines) == 0);
        CHECK(strncmp(text_at(text(0x2FE0)), "Reward: %", 9) == 0);
        *won = kept;
        memset(s_memory + glyphs, 0, 1024);
    }
    s_challenges = s_platinum = 0;
}

/* Oozla's Dynamo pickup: the scene that lets Ratchet move again plays though the Dynamo is owned (the
 * hint controller's +0x3C, 1 then, is 0 as the item is given); not before that, nor by another moby. */
static void oozla_dynamo_scene(openrac_mod_load_fn load, openrac_mod* mod, const r2_disc* disc) {
    s_disc = disc;
    openrac_api api = make_api(disc->version);
    CHECK(load_fresh(load, mod, &api) == 0 && s_failed[0] == 0 && s_frame != NULL);
    void (*pickup)(uint32_t) = (void (*)(uint32_t))hook_named("rac2.moby.dynamo_pickup.update");
    CHECK(pickup != NULL);
    if (pickup == NULL || s_frame == NULL) {
        return;
    }
    const uint32_t me = MOBY_BASE + 5u * 0x100u, controller = MOBY_BASE + 9u * 0x100u;
    const uint32_t shown = 0x002D0000u + 0x3Cu;
    int16_t oclass = 3107;
    tick(R2_OOZLA, 400);
    set32(me + 0x68u, 0x002D1000u);
    set32(0x002D1000u + 0xCu, 9u);
    set32(controller + 0x68u, 0x002D0000u);
    memcpy(s_memory + controller + 0xAAu, &oclass, 2);
    s_memory[OWNED + R2_DYNAMO] = 1;
    set32(shown, 1);
    s_memory[me + 0x20u] = 1; /* waiting for him */
    pickup(me);
    CHECK(get32(shown) == 1);
    s_memory[me + 0x20u] = 2; /* got */
    pickup(me);
    CHECK(get32(shown) == 0 && s_memory[OWNED + R2_DYNAMO] == 1);
    oclass = 500; /* not the controller */
    memcpy(s_memory + controller + 0xAAu, &oclass, 2);
    set32(shown, 1);
    pickup(me);
    CHECK(get32(shown) == 1);
    set32(0x002D1000u + 0xCu, 0xFFFFFFFFu); /* none named */
    pickup(me);
    CHECK(get32(shown) == 1);
    s_memory[me + 0x20u] = 0;
    s_memory[OWNED + R2_DYNAMO] = 0;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: rac2_load_test <library>\n");
        return 2;
    }
    void* lib = open_library(argv[1]);
    CHECK(lib != NULL);
    if (lib == NULL) {
        return 1;
    }
    openrac_mod_load_fn load = (openrac_mod_load_fn)symbol(lib, OPENRAC_MOD_LOAD);
    CHECK(load != NULL);

    s_memory = calloc(1, MEMORY_SIZE);
    set_env("OPENRAC_MOD_DATA_DIR", "item-randomizer-rac2-load-test-data");
    openrac_mod* mod = (openrac_mod*)&s_failed;

    openrac_api api = make_api("ntsc3");
    CHECK(load(&api, mod) != 0 && strstr(s_failed, "disc") != NULL && s_hook_count == 0);

    CHECK(sizeof k_r2_discs / sizeof k_r2_discs[0] == 3);
    for (size_t d = 0; d < sizeof k_r2_discs / sizeof k_r2_discs[0]; ++d) {
        play_disc(load, mod, &k_r2_discs[d]);
        new_places(load, mod, &k_r2_discs[d]);
        tweaks(load, mod, &k_r2_discs[d]);
        raritanium(load, mod, &k_r2_discs[d]);
        shack_start(load, mod, &k_r2_discs[d]);
        coordinates(load, mod, &k_r2_discs[d]);
        ap_places(load, mod, &k_r2_discs[d]);
        new_games_only(load, mod, &k_r2_discs[d]);
        seed_per_new_game(load, mod, &k_r2_discs[d]);
        thermanator_elevator(load, mod, &k_r2_discs[d]);
        boldan_any_hour(load, mod, &k_r2_discs[d]);
        skip_clank(load, mod, &k_r2_discs[d]);
        endako_apartment(load, mod, &k_r2_discs[d]);
        endako_clank_end(load, mod, &k_r2_discs[d]);
        platinum_touched(load, mod, &k_r2_discs[d]);
        landing_hide(load, mod, &k_r2_discs[d]);
        joba_lock(load, mod, &k_r2_discs[d]);
        item_puzzles_won(load, mod, &k_r2_discs[d]);
        reward_texts(load, mod, &k_r2_discs[d]);
        race_menu_lines(load, mod, &k_r2_discs[d]);
        oozla_dynamo_scene(load, mod, &k_r2_discs[d]);
    }

    if (s_failures == 0) {
        printf("rac2 load: all passed\n");
    }
    return s_failures != 0;
}
