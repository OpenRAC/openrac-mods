/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando's game tweaks (included by rac2.c): ArchipelagoRAC2's options, as its runtime
 * makes them (apply_options, progression, count_kill, play_query; from APRac2, MIT), on a game of
 * this seed. Each is its own setting; one whose hook point or interface the port lacks stays off and
 * the log says so, and the rest of the mod plays on.
 *
 *   - Skip Wupash Nebula: the ship section's done flag, at each level.
 *   - Remove Kill Rewards Degradation: each kill's reward scale at 100%. Remove Revisit Rewards
 *     Change: the scale's first-visit values, and the game's revisit bolts and experience asked of
 *     the mod (gameplay queries, 1.40) get their first-visit values.
 *   - Free Challenge Selection: every hoverbike and spaceship challenge can be chosen (gameplay
 *     queries, 1.40).
 *   - Enable Bolt Multiplier: while a kill counts (rac2.combat.count_kill), the multiplier shows on.
 *   - Nanotech and Weapon XP Multipliers: the experience tables scaled, from the game's own values
 *     (tables2.inc), at each level.
 *   - Raritanium Multiplier: each Raritanium the game adds (its counter up since the last tick, in
 *     the same level) is had that many times over; the counter read again after a load, so a save
 *     loaded or a level changed is not multiplied. The mod itself gives no Raritanium.
 *   - Extended Weapon Progression: every weapon's records chained to its last, and a weapon with
 *     the experience levels up again (rac2.weapon.level_up), each tick, with the game's message of
 *     the upgrade (help_show_message_for_id; a RaC1 weapon's third version its own, 0x268C plus the
 *     record, as APRac2 has it). Its experience bar is red while its version has experience to
 *     reach, else blue (rac2.item.colors), as APRac2 draws it outside challenge mode too.
 */



static void (*s_kill)(uint32_t moby, int32_t type);
static void (*s_level_up)(int32_t item);
static void (*s_item_colors)(int32_t id, uint32_t first, uint32_t second, uint32_t tint);
static void (*s_upgrade_message)(int32_t item);          /* help_show_message_for_id */
static void (*s_set_message)(int32_t text, int32_t arg); /* value_set_entry_by_index */

/* help_show_message_for_id and value_set_entry_by_index on each disc (OpenRAC's names for them). */
static const struct { const char* version; const char* message; const char* set; } k_message_fns[] = {
    {"ntsc", "func_00288508", "func_002B0A18"},
    {"pal", "FUN_00288E20", "FUN_002B1588"},
    {"ntsc2", "FUN_00288F30", "FUN_002B1880"},
};
#define BAR_BLUE 0x55F0C070u  /* the game's experience bar, its default */
#define BAR_RED_A 0x6049C1FFu /* and its two colours while a version has experience to reach */
#define BAR_RED_B 0x60001EFFu
#define RECORD_ENABLED 0x00
#define RAC1_MEGA_FIRST 0x72  /* the RaC1 weapons' third versions' records, 0x72..0x76 */
#define RAC1_MEGA_LAST 0x76
#define RAC1_MEGA_TEXT 0x268C
static uint8_t* table_at(int32_t offset);
static int s_tweak_wupash, s_tweak_multiplier, s_tweak_revisit, s_tweak_kills, s_tweak_challenges;
static int s_tweak_arenas; /* Extra Arena Challenge Locations: every arena challenge chosen from the start */
static int s_tweak_arena_xp; /* Remove Arena Rewards Degradation */
static int s_tweak_extend, s_tweak_weapon_xp = 100, s_tweak_nanotech_xp = 100;
static int s_tweak_raritanium = 1;
static int32_t s_raritanium_last = -1;
static uint32_t s_raritanium_loads = 0xFFFFFFFFu;
static uint32_t s_tweak_loads = 0xFFFFFFFFu;
static int32_t s_decoy_ammo = -1;

#define WEAPON_RECORD 0xE0u
#define RECORD_XP 0x6Cu
#define RECORD_NEXT 0x4Au
#define RECORD_STATE 0x04u /* the version's flag: 0 a first playthrough's, else challenge mode's */
#define RECORD_KEPT 3      /* a flag the game never levels up from */
#define NANOTECH_XP (-0x310 + 4)
#define DECOY_GLOVE 0x11u
#define WALLOPER 0x35u
#define WALLOPER_PENDING 0x31u

static void kill_hook(uint32_t moby, int32_t type) {
    if (!rando_on()) {
        s_kill(moby, type);
        return;
    }
    uint8_t* flag = byte_at(s_disc->multiplier);
    const uint8_t real = *flag;
    *flag = 1;
    s_kill(moby, type);
    *flag = real;
}

static void level_up_hook(int32_t item) {
    s_level_up(item);
}

/* Extended Weapon Progression's experience bar: red while the weapon's version has experience to
 * reach (its record's goal above 0), blue else, in and out of challenge mode (APRac2's rule). */
static void item_colors_hook(int32_t id, uint32_t first, uint32_t second, uint32_t tint) {
    s_item_colors(id, first, second, tint);
    if (!rando_on() || !s_tweak_extend || id < 0 || id >= R2_ITEM_COUNT || first == 0 || second == 0) {
        return;
    }
    const int32_t at = (int32_t)*byte_at(s_disc->subid + (uint32_t)id) * (int32_t)WEAPON_RECORD;
    int32_t enabled, goal;
    memcpy(&enabled, table_at(at + RECORD_ENABLED), 4);
    memcpy(&goal, table_at(at + (int32_t)RECORD_XP), 4);
    const int red = enabled != 0 && goal > 0;
    const uint32_t a = red ? BAR_RED_A : BAR_BLUE, b = red ? BAR_RED_B : BAR_BLUE;
    memcpy(OPENRAC_G(s_api, first), &a, 4);
    memcpy(OPENRAC_G(s_api, second), &b, 4);
}

/* The game's message of an upgrade, as its own level-ups show it; a RaC1 weapon's third version's
 * is its own text (the game has none in its list for it). */
static void upgrade_message(int item) {
    if (s_upgrade_message == NULL) {
        return;
    }
    s_upgrade_message(item);
    const int record = *byte_at(s_disc->subid + (uint32_t)item);
    if (s_set_message != NULL && record >= RAC1_MEGA_FIRST && record <= RAC1_MEGA_LAST) {
        s_set_message(RAC1_MEGA_TEXT + record, -1);
    }
}

static void query_hook(void* user, openrac_play_query* query) {
    (void)user;
    if (query == NULL || query->size < sizeof(openrac_play_query) || !rando_on()) {
        return;
    }
    if (query->kind == OPENRAC_PLAY_QUERY_CHALLENGE_AVAILABLE
        && (s_tweak_challenges
            || (query->index == 0 && s_tweak_arenas && (s_plan.settings.rac2 & R2O_ARENAS)))) {
        query->value = 1; /* index 0: an arena's (its previous challenge won), 1 a ship's, 2 a race's */
    } else if ((query->kind == OPENRAC_PLAY_QUERY_REVISIT_BOLTS
                || query->kind == OPENRAC_PLAY_QUERY_REVISIT_XP)
               && s_tweak_revisit && query->alternate > 0) {
        // The first visit's. An enemy only there on revisits has none (42: Barlow's, Notak's and
        // Todano's), and keeps its own.
        query->value = query->alternate;
    }
}

/* A place in the weapon table, `offset` bytes from its start (the nanotech table is below it). The
 * table is relocated, then the offset added: OpenRAC moves each level's copy of the table, and pairs
 * an address with the level's only within 0x100 bytes of a global it knows, so a record's own
 * address (record * 0xE0 past the start) would be moved as its neighbours, not with the table. */
static uint8_t* table_at(int32_t offset) {
    return field_at(s_disc->weapon_table, offset);
}

static void put16(uint8_t* at, uint16_t v) {
    memcpy(at, &v, 2);
}

/* The experience tables at their multipliers, Extended Weapon Progression's records added. */
static void experience_tables(void) {
    if (s_tweak_weapon_xp != 100 || s_tweak_extend) {
        int xp[256], next[256];
        uint8_t known[256] = {0};
        const double factor = 1.0 / (s_tweak_weapon_xp * 0.01);
        for (size_t k = 0; k < sizeof k_weapon_xp / sizeof k_weapon_xp[0]; ++k) {
            const int r = k_weapon_xp[k].record;
            xp[r] = (int)(k_weapon_xp[k].xp * factor);
            next[r] = k_weapon_xp[k].next;
            known[r] = 1;
        }
        for (size_t k = 0; s_tweak_extend && k < sizeof k_extended / sizeof k_extended[0]; ++k) {
            const int tier2 = k_extended[k].tier2, b = k_extended[k].base, tier3 = k_extended[k].tier3;
            int required = (int)(0x600 * factor);
            if (known[b] && known[tier3]) {
                required = xp[b] + (int)(xp[tier3] * 0.5);
                xp[tier3] += required;
            }
            xp[tier2] = required;
            next[tier2] = tier3;
            known[tier2] = 1;
        }
        for (int r = 0; r < 256; ++r) {
            if (!known[r]) {
                continue;
            }
            const int32_t record = r * (int32_t)WEAPON_RECORD;
            put16(table_at(record + (int32_t)RECORD_XP), (uint16_t)(xp[r] > 65535 ? 65535 : xp[r]));
            *table_at(record + (int32_t)RECORD_NEXT) = (uint8_t)next[r];
        }
    }
    if (s_tweak_nanotech_xp != 100) {
        const double factor = 1.0 / (s_tweak_nanotech_xp * 0.01);
        for (size_t i = 0; i < sizeof k_nanotech_xp / sizeof k_nanotech_xp[0]; ++i) {
            const int v = (int)(k_nanotech_xp[i] * factor);
            put16(table_at(NANOTECH_XP + 4 * (int)i), (uint16_t)(v > 65535 ? 65535 : v));
        }
    }
}

/* At each level: the flags and tables the tweaks set. */
static void tweaks_level(void) {
    if (s_tweak_wupash) {
        *byte_at(s_disc->wupash) = 1;
    }
    if (s_tweak_kills) {
        memset(byte_at(s_disc->kill_scale), 100, 32);
    } else if (s_tweak_revisit) {
        static const uint8_t base[8] = {100, 50, 40, 30, 25, 20, 15, 10};
        for (uint32_t i = 0; i < 32; ++i) {
            *byte_at(s_disc->kill_scale + i) = base[i % 8];
        }
    }
    // An arena challenge's kill's experience is its base until its kills times two pass its cap
    // (g_reward_cap_table, the 20 shorts after the kill scale tables: SetDeathBits), then shrinks.
    // Remove Arena Rewards Degradation: a cap no count passes keeps it the base (Maktar's and Joba's
    // copy, relocated). The base itself (g_base_reward_table, the 19 shorts after the caps) is 27 or
    // 81 in 32nds of a point, under a point a kill on Maktar, and none in two of Joba's challenges. So
    // it is raised to what the planet's own enemies give: a Thugs-4-Less Brute's 143 on Maktar, a Joba
    // Tribesman's 386 on Joba. Their bolts are a fixed amount either way.
    if (s_tweak_arena_xp) {
        uint8_t* cap = field_at(s_disc->kill_scale + 32u, 0);
        for (int i = 0; i < 20; ++i) {
            cap[2 * i] = 0xFF;
            cap[2 * i + 1] = 0x7F;
        }
        for (int i = 0; i < 19; ++i) {
            // Maktar's 10, then Joba's 9: its three timed swarms (90 in 90 seconds, worth 36 of the
            // others' 81 in the game; the Lancer's; 100 in 100 seconds) are worth that part.
            const int xp = i < 10 ? 143 : i == 14 || i >= 17 ? 172 : 386;
            cap[40 + 2 * i] = (uint8_t)xp;
            cap[41 + 2 * i] = (uint8_t)(xp >> 8);
        }
    }
    experience_tables();
}

/* Whether a weapon's version (its record) has the experience to level up to a next one. */
static int record_due(int item, int record) {
    if (record <= 0) {
        return 0;
    }
    const int32_t at = record * (int32_t)WEAPON_RECORD;
    uint16_t threshold, next;
    memcpy(&threshold, table_at(at + (int32_t)RECORD_XP), 2);
    memcpy(&next, table_at(at + (int32_t)RECORD_NEXT), 2);
    return next != 0 && threshold != 0
           && (int32_t)get32(s_disc->weapon_xp + (uint32_t)item * 4u) / 32 >= threshold;
}

/* The weapon held, owned, when its version is the game's to level up with its upgrade animation
 * (hero_update_collection_progress: the hero's held weapon waits for him to be ready, then plays it
 * and levels up as it ends); the game's version flag 3 it never levels. Else -1. */
static int held_upgrade(void) {
    const int32_t item = (int32_t)get32(s_disc->equipped);
    if (!s_tweak_extend || s_level_up == NULL || s_progress == NULL || item <= 0 || item >= R2_ITEM_COUNT
        || !*owned(item)) {
        return -1;
    }
    const int record = *byte_at(s_disc->subid + (uint32_t)item);
    if (record <= 0 || *table_at(record * (int32_t)WEAPON_RECORD + (int32_t)RECORD_STATE) == RECORD_KEPT) {
        return -1;
    }
    int32_t goal; /* the game reads the goal as a word; the tables put its low half */
    memcpy(&goal, table_at(record * (int32_t)WEAPON_RECORD + (int32_t)RECORD_XP), 4);
    return (goal >> 16) == 0 ? item : -1;
}

/* Around the game's collection update: the held weapon's version due shows the game ungated (its
 * flag 0; Extended Weapon Progression's chained versions are flagged as challenge mode's), so the
 * game plays its upgrade animation for it, as for a first playthrough's own; its flag back after. */
static uint8_t* s_lifted;
static uint8_t s_lifted_flag;
static void progression_lift(void) {
    s_lifted = NULL;
    const int item = held_upgrade();
    if (item < 0) {
        return;
    }
    const int record = *byte_at(s_disc->subid + (uint32_t)item);
    uint8_t* flag = table_at(record * (int32_t)WEAPON_RECORD + (int32_t)RECORD_STATE);
    if (*flag != 0 && record_due(item, record)) {
        s_lifted = flag;
        s_lifted_flag = *flag;
        *flag = 0;
    }
}
static void progression_drop(void) {
    if (s_lifted != NULL) {
        *s_lifted = s_lifted_flag;
        s_lifted = NULL;
    }
}

/* Extended Weapon Progression: a weapon with its record's experience levels up again; the held one
 * the game's (held_upgrade), with its animation; a RaC1 weapon's third version got so, its text. */
static int s_held_item = -1, s_held_record = -1;
static void progression_tick(void) {
    const int held = held_upgrade();
    const int held_record = held >= 0 ? *byte_at(s_disc->subid + (uint32_t)held) : -1;
    if (held >= 0 && held == s_held_item && held_record != s_held_record && s_set_message != NULL
        && held_record >= RAC1_MEGA_FIRST && held_record <= RAC1_MEGA_LAST) {
        s_set_message(RAC1_MEGA_TEXT + held_record, -1);
    }
    s_held_item = held, s_held_record = held_record;
    const int32_t decoy = (int32_t)get32(s_disc->ammo + DECOY_GLOVE * 4u);
    if (s_decoy_ammo >= 0 && decoy < s_decoy_ammo) {
        const uint32_t at = s_disc->weapon_xp + DECOY_GLOVE * 4u;
        set32(at, get32(at) + 0x180u);
    }
    s_decoy_ammo = decoy;
    const int32_t pending = (int32_t)get32(s_disc->weapon_xp + WALLOPER_PENDING * 4u);
    if (pending > 0) {
        set32(s_disc->weapon_xp + WALLOPER_PENDING * 4u, 0);
        if (get32(s_disc->equipped) == WALLOPER) {
            const uint32_t at = s_disc->weapon_xp + WALLOPER * 4u;
            set32(at, get32(at) + (uint32_t)pending);
        }
    }
    for (size_t w = 0; w < r2_start_weapon_count; ++w) {
        const int item = r2_start_weapons[w].item;
        if (!*owned(item) || item == held) {
            continue;
        }
        for (int step = 0; step < 4; ++step) {
            const int record = *byte_at(s_disc->subid + (uint32_t)item);
            if (!record_due(item, record)) {
                break;
            }
            s_level_up(item);
            if (*byte_at(s_disc->subid + (uint32_t)item) == record) {
                break;
            }
            upgrade_message(item);
        }
    }
}

/* Raritanium Multiplier: the counter's rise since the last tick, in the same level, multiplied. */
static void raritanium_tick(const openrac_play_status* st) {
    int32_t now = (int32_t)get32(s_disc->raritanium);
    if (st->loads == s_raritanium_loads && s_raritanium_last >= 0 && now > s_raritanium_last) {
        int64_t total = s_raritanium_last + (int64_t)(now - s_raritanium_last) * s_tweak_raritanium;
        if (total > 0x7FFFFFFF) {
            total = 0x7FFFFFFF;
        }
        now = (int32_t)total;
        set32(s_disc->raritanium, (uint32_t)now);
    }
    s_raritanium_loads = st->loads;
    s_raritanium_last = now;
}

static void tweaks_tick(const openrac_play_status* st) {
    if (s_tweak_raritanium > 1) {
        raritanium_tick(st);
    }
    if (st->phase == OPENRAC_PLAY_PLAYING && st->loads != s_tweak_loads) {
        s_tweak_loads = st->loads;
        tweaks_level();
    }
    if (s_tweak_extend && s_level_up != NULL && st->phase == OPENRAC_PLAY_PLAYING) {
        progression_tick();
    }
}

static int clamp_setting(const openrac_api* api, openrac_mod* mod, const char* key, int lo, int hi) {
    const int64_t v = api->setting_int != NULL ? api->setting_int(mod, key) : 100;
    return v < lo ? lo : v > hi ? hi : (int)v;
}

static void tweak_off(const char* setting, const char* why) {
    char line[200];
    snprintf(line, sizeof line, "item randomizer: %s is off: %s", setting, why);
    log_line(OPENRAC_LOG_WARN, line);
}

static void tweaks_install(const openrac_api* api, openrac_mod* mod) {
    s_tweak_loads = 0xFFFFFFFFu;
    s_decoy_ammo = -1;
    s_kill = NULL;
    s_level_up = NULL;
    s_item_colors = NULL;
    s_upgrade_message = NULL;
    s_set_message = NULL;
    s_tweak_wupash = api->setting_bool(mod, "skip_wupash_nebula");
    s_tweak_kills = api->setting_bool(mod, "no_kill_reward_degradation");
    s_tweak_arena_xp = api->setting_bool(mod, "no_arena_reward_degradation");
    s_tweak_revisit = api->setting_bool(mod, "no_revisit_reward_change");
    s_tweak_challenges = api->setting_bool(mod, "free_challenge_selection");
    s_tweak_arenas = api->setting_bool(mod, "extra_arena_challenge_locations");
    s_tweak_multiplier = api->setting_bool(mod, "enable_bolt_multiplier");
    s_tweak_extend = api->setting_bool(mod, "extend_weapon_progression");
    s_tweak_weapon_xp = clamp_setting(api, mod, "weapon_xp_multiplier", 30, 600);
    s_tweak_nanotech_xp = clamp_setting(api, mod, "nanotech_xp_multiplier", 20, 600);
    s_tweak_raritanium = api->setting_int != NULL ? clamp_setting(api, mod, "raritanium_multiplier", 1, 30) : 1;
    s_raritanium_last = -1;
    s_raritanium_loads = 0xFFFFFFFFu;

    if (s_tweak_multiplier
        && !try_hook(api, mod, "rac2.combat.count_kill", "void(u32,i32)", (void*)kill_hook,
                     (void**)&s_kill)) {
        tweak_off("Enable Bolt Multiplier", "this OpenRAC has no hook point rac2.combat.count_kill");
        s_tweak_multiplier = 0;
    }
    if (s_tweak_extend
        && !try_hook(api, mod, "rac2.weapon.level_up", "void(i32)", (void*)level_up_hook,
                     (void**)&s_level_up)) {
        tweak_off("Extended Weapon Progression's level-ups past level 2",
                  "this OpenRAC has no hook point rac2.weapon.level_up");
        s_level_up = NULL;
    }
    if (s_tweak_extend) {
        if (!try_hook(api, mod, "rac2.item.colors", "void(i32,u32,u32,u32)", (void*)item_colors_hook,
                      (void**)&s_item_colors)) {
            tweak_off("Extended Weapon Progression's red experience bars",
                      "this OpenRAC has no hook point rac2.item.colors");
        }
        for (size_t i = 0; api->function != NULL && i < sizeof k_message_fns / sizeof k_message_fns[0]; ++i) {
            if (strcmp(k_message_fns[i].version, s_disc->version) == 0) {
                s_upgrade_message = (void (*)(int32_t))api->function(k_message_fns[i].message);
                s_set_message = (void (*)(int32_t, int32_t))api->function(k_message_fns[i].set);
            }
        }
        if (s_upgrade_message == NULL) {
            tweak_off("Extended Weapon Progression's upgrade messages",
                      "this OpenRAC has no help_show_message_for_id for this disc");
        }
    }

    uint32_t kinds = (s_tweak_challenges || s_tweak_arenas ? OPENRAC_PLAY_QUERY_CHALLENGE_AVAILABLE : 0)
                     | (s_tweak_revisit ? OPENRAC_PLAY_QUERY_REVISIT_BOLTS | OPENRAC_PLAY_QUERY_REVISIT_XP : 0);
    if (kinds != 0) {
        const play_query_api* q = play_query_host(api);
        if (q == NULL || q->on_play_query(mod, kinds, query_hook, NULL) != OPENRAC_HOOK_OK) {
            if (s_tweak_challenges) {
                tweak_off("Free Challenge Selection", "it needs OpenRAC mod API 1.40 (the dev launcher for now)");
                s_tweak_challenges = 0;
            }
            if (s_tweak_arenas) {
                tweak_off("Extra Arena Challenge Locations' unlock of every arena challenge",
                          "it needs OpenRAC mod API 1.40 (the dev launcher for now)");
                s_tweak_arenas = 0;
            }
            if (s_tweak_revisit) {
                tweak_off("Remove Revisit Rewards Change's revisit bolts and experience",
                          "they need OpenRAC mod API 1.40 (the dev launcher for now)");
            }
        }
    }
}
