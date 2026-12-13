/* SPDX-License-Identifier: GPL-3.0-or-later
 * Checks not in the pool yet: the hoverbike races, the Megacorp Games' and Joba's arena challenges,
 * the crystals and moon crystals, Slim Cognito's weapon mods and ship upgrades, the weapons'
 * upgrades and the nanotech levels. Their hooks run the game's own code and only say in the log what
 * they saw ("check seen: ..."): none is a location yet, so nothing is marked had or given. A hook
 * point this OpenRAC lacks is not taken (the race, arena, crystal and Slim Cognito ones are an
 * OpenRAC after SDK 1.43's).
 *
 * The save's words around the bolts are at the same offsets on the three discs: the crystals, which
 * the ship upgrades spend, the word after the bolts; the hero's most health (4, one for each nanotech
 * level, one for each Nanotech Boost) the next; each weapon's mod bits (two for each of its three
 * mods) a byte by item from the bolts + 0x88 (D_001A7A80, NTSC-U v1.01). */

#define CHECK_CRYSTALS 4u
#define CHECK_HEALTH 8u
#define CHECK_MODS 0x88u
#define CHECK_BASE_HEALTH 4

static void (*s_race_win)(int32_t course);
static void (*s_maktar_win)(uint32_t moby, int32_t challenge);
static void (*s_joba_win)(uint32_t moby, int32_t challenge);
static void (*s_crystal)(uint32_t moby);
static void (*s_mod_buy)(uint32_t answer);
static void (*s_ship_buy)(uint32_t answer, uint32_t unused);
static int32_t (*s_mega_upgrade)(int32_t item);
static int s_nanotech_levels = -1;
static uint32_t s_nanotech_loads = 0xFFFFFFFFu;

static void check_seen(const char* what) {
    char line[200];
    snprintf(line, sizeof line, "item randomizer: check seen (not in the pool yet): %s", what);
    log_line(OPENRAC_LOG_INFO, line);
}

static int check_level(void) {
    return (int)get32(s_disc->map_index);
}

/* Barlow's and Joba's race controllers: the win counted, its byte of the story's flags after. */
static void race_win_hook(int32_t course) {
    s_race_win(course);
    const int level = check_level();
    const uint32_t first = level == R2_BARLOW ? 0x4Du : level == R2_JOBA ? 0x57u : 0u;
    char what[120];
    snprintf(what, sizeof what, "%s hoverbike race %d won (%u wins)",
             level == R2_BARLOW ? "Barlow" : level == R2_JOBA ? "Joba" : "a", (int)course + 1,
             first ? (unsigned)*byte_at(s_disc->progress + first + (uint32_t)course) : 0u);
    check_seen(what);
}

static void maktar_win_hook(uint32_t moby, int32_t challenge) {
    s_maktar_win(moby, challenge);
    char what[120];
    snprintf(what, sizeof what, "Megacorp Games (Maktar) challenge %d won", (int)challenge + 1);
    check_seen(what);
}

static void joba_win_hook(uint32_t moby, int32_t challenge) {
    s_joba_win(moby, challenge);
    char what[120];
    snprintf(what, sizeof what, "Joba arena challenge %d won", (int)challenge + 1);
    check_seen(what);
}

/* A crystal (Tabora) or moon crystal (Grelbin): the count rises as it runs out. */
static void crystal_hook(uint32_t moby) {
    const uint32_t before = get32(s_disc->bolts + CHECK_CRYSTALS);
    s_crystal(moby);
    const uint32_t after = get32(s_disc->bolts + CHECK_CRYSTALS);
    if (after > before) {
        char what[120];
        snprintf(what, sizeof what, "%s picked up (%u now)",
                 check_level() == R2_GRELBIN ? "a moon crystal" : "a crystal", (unsigned)after);
        check_seen(what);
    }
}

/* Slim Cognito's weapon mods: a mod's bit set in its weapon's byte. */
static void mod_buy_hook(uint32_t answer) {
    uint8_t before[R2_ITEM_COUNT];
    memcpy(before, byte_at(s_disc->bolts + CHECK_MODS), sizeof before);
    s_mod_buy(answer);
    const uint8_t* after = byte_at(s_disc->bolts + CHECK_MODS);
    for (int item = 0; item < R2_ITEM_COUNT; ++item) {
        for (int mod = 0; mod < 3; ++mod) {
            const uint8_t bit = (uint8_t)(1u << (mod * 2));
            if ((after[item] & bit) && !(before[item] & bit)) {
                char what[120];
                snprintf(what, sizeof what, "Slim Cognito's weapon mod %d for the %s bought", mod + 1,
                         r2_item_name(item));
                check_seen(what);
            }
        }
    }
}

/* Slim Cognito's ship upgrades: paid in crystals. */
static void ship_buy_hook(uint32_t answer, uint32_t unused) {
    const uint32_t before = get32(s_disc->bolts + CHECK_CRYSTALS);
    s_ship_buy(answer, unused);
    const uint32_t after = get32(s_disc->bolts + CHECK_CRYSTALS);
    if (after < before) {
        char what[120];
        snprintf(what, sizeof what, "Slim Cognito's ship upgrade bought (%u crystals)", (unsigned)(before - after));
        check_seen(what);
    }
}

/* A weapon's version stepped on (rac2.weapon.level_up, Extended Weapon Progression's own steps). */
static void check_weapon_upgrade(int item, int record_before) {
    if (item <= 0 || item >= R2_ITEM_COUNT) {
        return;
    }
    const int record = *byte_at(s_disc->subid + (uint32_t)item);
    if (record != record_before) {
        char what[120];
        snprintf(what, sizeof what, "the %s upgraded (its record %d to %d)", r2_item_name(item), record_before, record);
        check_seen(what);
    }
}

/* Challenge mode's Mega upgrades, bought at a vendor (rac2.item.upgrade). */
static int32_t mega_upgrade_hook(int32_t item) {
    const int before = item > 0 && item < R2_ITEM_COUNT ? *byte_at(s_disc->subid + (uint32_t)item) : 0;
    const int32_t moved = s_mega_upgrade(item);
    if (moved) {
        check_weapon_upgrade(item, before);
    }
    return moved;
}

/* Around the game's collection update (progress_hook): the most health, less the base and the
 * Nanotech Boosts the update counted, is the nanotech levels had by experience. */
static void check_nanotech(void) {
    int boosts = 0;
    for (int k = 0; k < R2_NANOTECH_COUNT; ++k) {
        boosts += *byte_at(s_disc->nanotech + (uint32_t)k) != 0;
    }
    const int levels = (int)get32(s_disc->bolts + CHECK_HEALTH) - CHECK_BASE_HEALTH - boosts;
    if (s_nanotech_levels >= 0 && levels > s_nanotech_levels) {
        char what[120];
        snprintf(what, sizeof what, "nanotech level %d reached", levels);
        check_seen(what);
    }
    s_nanotech_levels = levels;
}

static void checks_tick(const openrac_play_status* st) {
    if (st->loads != s_nanotech_loads) {
        s_nanotech_loads = st->loads; /* a game loaded: its levels are not new */
        s_nanotech_levels = -1;
    }
}

static void checks_install(const openrac_api* api, openrac_mod* mod) {
    s_nanotech_levels = -1;
    s_nanotech_loads = 0xFFFFFFFFu;
    try_hook(api, mod, "rac2.race.win", "void(i32)", (void*)race_win_hook, (void**)&s_race_win);
    try_hook(api, mod, "rac2.arena.maktar_win", "void(u32,i32)", (void*)maktar_win_hook, (void**)&s_maktar_win);
    try_hook(api, mod, "rac2.arena.joba_win", "void(u32,i32)", (void*)joba_win_hook, (void**)&s_joba_win);
    try_hook(api, mod, "rac2.moby.crystal_pickup.update", "void(u32)", (void*)crystal_hook, (void**)&s_crystal);
    try_hook(api, mod, "rac2.mod_vendor.buy", "void(u32)", (void*)mod_buy_hook, (void**)&s_mod_buy);
    try_hook(api, mod, "rac2.ship_vendor.buy", "void(u32,u32)", (void*)ship_buy_hook, (void**)&s_ship_buy);
    try_hook(api, mod, "rac2.item.upgrade", "i32(i32)", (void*)mega_upgrade_hook, (void**)&s_mega_upgrade);
}
