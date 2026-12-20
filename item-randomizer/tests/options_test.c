/* SPDX-License-Identifier: GPL-3.0-or-later
 * Panda291's RAC1 options in the item randomizer (rando.h, src/seed.c, src/solver.c):
 *   - the code's X: prefix carries each, and a code without them has none (it reads and places as
 *     before: tests/seed_test.c and tests/solver_test.c pin that);
 *   - a mistyped or impossible X: is no code;
 *   - every option's seeds are beatable and strand nothing, and each does what it says: the packs,
 *     helmets and boots kept where the game has them; the skill points shuffled with a gold bolt
 *     each; a progressive set only where all of it is shuffled, never with its items beside it;
 *     gold bolt packs; the vendor logic's purchases after the Metal Detector (only_metal_detector);
 *     Random Item's starting gadgets.
 *
 * Usage: item_randomizer_options_test [seeds per setting] [first seed]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "rando.h"

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c);                                \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

static int same(const rando_settings* a, const rando_settings* b) {
    return a->seed == b->seed && a->pools == b->pools && a->keep_start == b->keep_start
           && a->difficulty == b->difficulty && a->start_weapons == b->start_weapons
           && a->gold_progression == b->gold_progression && a->random_start == b->random_start
           && a->keep_gadgets == b->keep_gadgets && a->skill_points == b->skill_points
           && a->vendor_logic == b->vendor_logic && a->progressive_weapons == b->progressive_weapons
           && a->progressive_packs == b->progressive_packs
           && a->progressive_nanotech == b->progressive_nanotech && a->gold_pack == b->gold_pack;
}

static size_t row_named(const char* name) {
    for (size_t i = 0; i < rando_location_count; ++i) {
        if (strcmp(rando_locations[i].name, name) == 0) return i;
    }
    fprintf(stderr, "no row %s\n", name);
    exit(1);
}

/* ---- the code ---- */

static void codes(void) {
    rando_settings s = {0};
    s.seed = 0x123456789Aull;
    s.pools = POOL_EXTENDED_ALL;
    s.keep_start = 1;
    s.difficulty = DIFFICULTY_STANDARD;
    char code[RANDO_CODE_SIZE], plain[RANDO_CODE_SIZE];

    // None of the options: no X:.
    rando_encode(&s, plain);
    CHECK(strchr(plain, ':') == NULL);

    // Each field, at each of its values, survives a round trip, after the other prefixes.
    for (int keep = 0; keep < 8; ++keep)
        for (int skill = 0; skill < 2; ++skill)
            for (int vendor = 0; vendor < 3; ++vendor)
                for (int weapons = 0; weapons < 3; ++weapons)
                    for (int packs = 0; packs < 4; ++packs)
                        for (int nano = 0; nano < 4; ++nano)
                            for (int gold = 0; gold <= RANDO_GOLD_PACK_MAX; gold += 13) {
                                rando_settings t = s;
                                t.keep_gadgets = (uint8_t)keep;
                                t.skill_points = (uint8_t)skill;
                                t.vendor_logic = (uint8_t)vendor;
                                t.progressive_weapons = (uint8_t)weapons;
                                t.progressive_packs = (uint8_t)packs;
                                t.progressive_nanotech = (uint8_t)nano;
                                t.gold_pack = (uint8_t)(gold > 1 ? gold : 0);
                                t.random_start = (uint8_t)(keep & 1);
                                t.gold_progression = (uint8_t)(packs & 1);
                                rando_settings_normalize(&t);
                                rando_encode(&t, code);
                                CHECK(strlen(code) < RANDO_CODE_SIZE);
                                const int any = keep || skill || vendor || weapons || packs || nano
                                                || gold > 1;
                                const char* x = strstr(code, "X");
                                CHECK(any ? (x != NULL && x[5] == ':') : strcmp(code + strlen(code) - 14, plain + strlen(plain) - 14) == 0);
                                rando_settings back = {0};
                                CHECK(rando_decode(code, &back) && same(&t, &back));

                                // A changed character of the X: is a different code, or none.
                                if (any) {
                                    char bad[RANDO_CODE_SIZE];
                                    strcpy(bad, code);
                                    const size_t at = (size_t)(x - code) + 1;
                                    bad[at] = bad[at] == '0' ? '1' : '0';
                                    rando_settings other = back;
                                    CHECK(!rando_decode(bad, &other) || !same(&other, &back));
                                }
                            }

    // Random Item: carried in the X:, after no N: or U:.
    rando_settings t = s;
    t.start_weapons = RANDO_START_WEAPONS_RANDOM_ITEM;
    rando_encode(&t, code);
    CHECK(strstr(code, "N:") == NULL && strstr(code, "U:") == NULL && code[0] == 'X');
    rando_settings back = {0};
    CHECK(rando_decode(code, &back) && back.start_weapons == RANDO_START_WEAPONS_RANDOM_ITEM);

    // Impossible fields are no code: an empty X:, a gold bolt pack of 1 or without the gold bolts,
    // progressive weapons without the gold cases, Random Item at a shuffled start.
    char text[64];
    snprintf(text, sizeof text, "X0000:%s", plain);
    CHECK(!rando_decode(text, &back));
    rando_settings u = s;
    u.pools = POOL_ALL & ~POOL_GOLD;
    u.gold_pack = 8;
    rando_settings_normalize(&u);
    CHECK(u.gold_pack == 0);
    u = s;
    u.pools = POOL_ALL;
    u.progressive_weapons = RANDO_PROGRESSIVE_WEAPONS_PROGRESSIVE;
    rando_settings_normalize(&u);
    CHECK(u.progressive_weapons == RANDO_PROGRESSIVE_WEAPONS_NORMAL);
    u = s;
    u.keep_start = 0;
    u.start_weapons = RANDO_START_WEAPONS_RANDOM_ITEM;
    rando_settings_normalize(&u);
    CHECK(u.start_weapons == RANDO_START_WEAPONS_NONE);
}

/* The launcher's words into the settings (config.c). */
static void options(void) {
    rando_options o = {"options-test", 1, 1, 1, 1, 1, 1, "standard", 1, 1, 1, 0, "random_item", 1};
    o.keep_helmets = 1;
    o.skill_points = 1;
    o.vendor_logic = "only_metal_detector";
    o.progressive_weapons = "progressive";
    o.progressive_packs = "progressive_reversed";
    o.progressive_nanotech = "progressive_random";
    o.gold_pack = 8;
    rando_settings s;
    CHECK(rando_settings_of(&o, NULL, 1, &s) == SEED_FROM_WORD);
    CHECK(s.keep_gadgets == RANDO_KEEP_HELMETS && s.skill_points == 1);
    CHECK(s.vendor_logic == RANDO_VENDOR_LOGIC_METAL_DETECTOR);
    CHECK(s.progressive_weapons == RANDO_PROGRESSIVE_WEAPONS_PROGRESSIVE);
    CHECK(s.progressive_packs == RANDO_PROGRESSIVE_ORDER_REVERSED);
    CHECK(s.progressive_nanotech == RANDO_PROGRESSIVE_ORDER_RANDOM);
    CHECK(s.gold_pack == 8 && s.start_weapons == RANDO_START_WEAPONS_RANDOM_ITEM);

    // The manifest's defaults are the item randomizer's own game: no X:.
    rando_options d = {"options-test", 1, 1, 1, 1, 1, 1, "standard", 0, 1, 0, 0, "vanilla", 1};
    d.vendor_logic = "no_bolt_logic";
    d.progressive_weapons = "normal";
    d.progressive_packs = d.progressive_nanotech = "vanilla";
    d.gold_pack = 1;
    CHECK(rando_settings_of(&d, NULL, 1, &s) == SEED_FROM_WORD);
    char code[RANDO_CODE_SIZE];
    rando_encode(&s, code);
    CHECK(strncmp(code, "G:", 2) == 0 && strchr(code + 2, ':') == NULL); /* G: alone */
}

/* ---- the placements ---- */

typedef struct counts {
    int gold_rewards, gold_bolts, bolt_packs, progressive[RANDO_ITEM_COUNT];
} counts;

static counts count(const rando_plan* p) {
    counts c;
    memset(&c, 0, sizeof c);
    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_reward r = p->reward[i];
        c.gold_rewards += r.kind == REWARD_GOLD_BOLT;
        c.gold_bolts += rando_gold_count(r);
        c.bolt_packs += r.kind == REWARD_BOLTS;
        if (r.kind == REWARD_PROGRESSIVE && r.value < RANDO_ITEM_COUNT) ++c.progressive[r.value];
    }
    return c;
}

static int holds(const rando_plan* p, rando_reward r) {
    for (size_t i = 0; i < rando_location_count; ++i) {
        if (p->reward[i].kind == r.kind && p->reward[i].value == r.value) return 1;
    }
    return 0;
}

static void check_plan(const rando_plan* p) {
    const rando_settings* s = &p->settings;
    CHECK(rando_beatable(p, NULL) && rando_stranded(p) == 0);

    // The gadget rows kept give their own items.
    static const struct { uint8_t item, keep; } k_kept[] = {
        {ITEM_HELI_PACK, RANDO_KEEP_PACKS},     {ITEM_THRUSTER_PACK, RANDO_KEEP_PACKS},
        {ITEM_HYDRO_PACK, RANDO_KEEP_PACKS},    {ITEM_SONIC_SUMMONER, RANDO_KEEP_HELMETS},
        {ITEM_O2_MASK, RANDO_KEEP_HELMETS},     {ITEM_PILOTS_HELMET, RANDO_KEEP_HELMETS},
        {ITEM_GRINDBOOTS, RANDO_KEEP_BOOTS},    {ITEM_MAGNEBOOTS, RANDO_KEEP_BOOTS},
    };
    for (size_t k = 0; k < sizeof k_kept / sizeof k_kept[0]; ++k) {
        for (size_t i = 0; (s->keep_gadgets & k_kept[k].keep) && i < rando_location_count; ++i) {
            const rando_location* l = &rando_locations[i];
            if (l->kind == LOC_GIVE && l->vanilla.kind == REWARD_ITEM && l->vanilla.value == k_kept[k].item
                && p->start_weapon.kind == REWARD_NONE) {
                CHECK(!p->shuffled[i] && p->reward[i].kind == REWARD_ITEM
                      && p->reward[i].value == k_kept[k].item);
            }
        }
    }

    // The skill points: shuffled with their setting, else no place.
    int skills = 0;
    for (size_t i = 0; i < rando_location_count; ++i) {
        if (rando_locations[i].kind != LOC_SKILL) continue;
        ++skills;
        CHECK(p->shuffled[i] == s->skill_points);
        CHECK(s->skill_points || p->reward[i].kind == REWARD_NONE);
    }
    CHECK(skills == RANDO_SKILL_POINT_COUNT);

    // Gold bolts: Panda291's count with packs; else one a place, 30 more with the skill points.
    const counts c = count(p);
    if (s->gold_pack > 1) {
        CHECK(c.gold_rewards == 1 + (60 + s->gold_pack - 1) / s->gold_pack);
        CHECK(c.gold_bolts >= 40 && c.bolt_packs > 0);
    } else {
        CHECK(c.bolt_packs == 0 && c.gold_bolts == c.gold_rewards);
        CHECK(c.gold_rewards == 40 + (s->skill_points ? RANDO_SKILL_POINT_COUNT : 0)
              || !(s->pools & POOL_GOLD));
    }

    // A progressive set is all of its places or none, and its items are nowhere beside it.
    if (c.progressive[RANDO_PROGRESSIVE_PACKS]) {
        CHECK(s->progressive_packs && c.progressive[RANDO_PROGRESSIVE_PACKS] == 3);
        CHECK(!holds(p, (rando_reward){REWARD_ITEM, ITEM_HELI_PACK}));
        CHECK(!holds(p, (rando_reward){REWARD_ITEM, ITEM_THRUSTER_PACK}));
        CHECK(!holds(p, (rando_reward){REWARD_ITEM, ITEM_HYDRO_PACK}));
    } else if (s->progressive_packs && (s->pools & POOL_GADGETS) && !(s->keep_gadgets & RANDO_KEEP_PACKS)
               && p->start_weapon.kind == REWARD_NONE) {
        CHECK(0 && "progressive packs with every pack shuffled");
    }
    if (c.progressive[RANDO_PROGRESSIVE_NANOTECH]) {
        CHECK(s->progressive_nanotech && c.progressive[RANDO_PROGRESSIVE_NANOTECH] == 2);
        CHECK(!holds(p, (rando_reward){REWARD_SPECIAL, SPECIAL_PREMIUM_NANOTECH}));
        CHECK(!holds(p, (rando_reward){REWARD_SPECIAL, SPECIAL_ULTRA_NANOTECH}));
    }
    for (int w = ITEM_SUCK_CANNON; w < RANDO_ITEM_COUNT; ++w) {
        if (!c.progressive[w]) continue;
        CHECK(s->progressive_weapons == RANDO_PROGRESSIVE_WEAPONS_PROGRESSIVE && c.progressive[w] == 2);
        CHECK(!holds(p, (rando_reward){REWARD_ITEM, (uint8_t)w}));
        CHECK(!holds(p, (rando_reward){REWARD_GOLD_WEAPON, (uint8_t)w}));
    }

    // The orders are each set's items, once each.
    int seen = 0;
    for (int k = 0; k < 3; ++k) seen |= 1 << (p->pack_order[k] - ITEM_HELI_PACK);
    CHECK(seen == 7);
    CHECK(p->nanotech_order[0] != p->nanotech_order[1]);
}

/* Only Metal Detector: every purchase of 7,500 bolts or more comes after the Metal Detector. */
static void check_metal_detector(const rando_plan* p) {
    int spheres[RANDO_MAX_LOCATIONS];
    CHECK(rando_beatable(p, spheres));
    int detector = -1;
    for (size_t i = 0; i < rando_location_count; ++i) {
        if (p->reward[i].kind == REWARD_ITEM && p->reward[i].value == ITEM_METAL_DETECTOR) detector = spheres[i];
    }
    CHECK(detector >= 0);
    static const char* const k_priced[] = {
        "Rilgar: the shady salesman", "Orxon: the vendor's Visibomb Gun", "Oltanis: the vendor's Tesla Claw",
        "Batalia: the vendor's Devastator", "Orxon: Ultra Nanotech",
    };
    for (size_t k = 0; k < sizeof k_priced / sizeof k_priced[0]; ++k) {
        const int sphere = spheres[row_named(k_priced[k])];
        CHECK(sphere < 0 || sphere > detector);
    }
}

int main(int argc, char** argv) {
    const long seeds = argc > 1 ? atol(argv[1]) : 40;
    const long first = argc > 2 ? atol(argv[2]) : 1;
    codes();
    options();

    // Each option on its own and with the others, over the pools that matter to it.
    static const struct {
        const char* name;
        uint8_t pools, keep, skill, vendor, weapons, packs, nano, gold, start;
    } k_settings[] = {
        {"packs kept", POOL_EXTENDED_ALL, RANDO_KEEP_PACKS, 0, 0, 0, 0, 0, 0, 0},
        {"helmets and boots kept", POOL_EXTENDED_ALL, RANDO_KEEP_HELMETS | RANDO_KEEP_BOOTS, 0, 0, 0, 0, 0, 0, 0},
        {"skill points", POOL_EXTENDED_ALL, 0, 1, 0, 0, 0, 0, 0, 0},
        {"skill points, few pools", POOL_GADGETS | POOL_PLANETS, 0, 1, 0, 0, 0, 0, 0, 0},
        {"all bolts", POOL_EXTENDED_ALL, 0, 0, RANDO_VENDOR_LOGIC_ALL_BOLTS, 0, 0, 0, 0, 0},
        {"only metal detector", POOL_EXTENDED_ALL, 0, 0, RANDO_VENDOR_LOGIC_METAL_DETECTOR, 0, 0, 0, 0, 0},
        {"progressive weapons", POOL_EXTENDED_ALL, 0, 0, 0, RANDO_PROGRESSIVE_WEAPONS_PROGRESSIVE, 0, 0, 0, 0},
        {"vanilla gold weapons", POOL_EXTENDED_ALL, 0, 0, 0, RANDO_PROGRESSIVE_WEAPONS_VANILLA, 0, 0, 0, 0},
        {"progressive packs", POOL_EXTENDED_ALL, 0, 0, 0, 0, RANDO_PROGRESSIVE_ORDER_FORWARD, 0, 0, 0},
        {"progressive packs reversed", POOL_EXTENDED_ALL, 0, 0, 0, 0, RANDO_PROGRESSIVE_ORDER_REVERSED, 0, 0, 0},
        {"progressive packs random, kept", POOL_EXTENDED_ALL, RANDO_KEEP_PACKS, 0, 0, 0, RANDO_PROGRESSIVE_ORDER_RANDOM, 0, 0, 0},
        {"progressive nanotech", POOL_EXTENDED_ALL, 0, 0, 0, 0, 0, RANDO_PROGRESSIVE_ORDER_RANDOM, 0, 0},
        {"gold bolt packs of 8", POOL_EXTENDED_ALL, 0, 0, 0, 0, 0, 0, 8, 0},
        {"gold bolt packs of 40, skill points", POOL_EXTENDED_ALL, 0, 1, 0, 0, 0, 0, 40, 0},
        {"random item", POOL_EXTENDED_ALL, 0, 0, 0, 0, 0, 0, 0, RANDO_START_WEAPONS_RANDOM_ITEM},
        {"everything", POOL_EXTENDED_ALL, 0, 1, RANDO_VENDOR_LOGIC_ALL_BOLTS,
         RANDO_PROGRESSIVE_WEAPONS_PROGRESSIVE, RANDO_PROGRESSIVE_ORDER_RANDOM,
         RANDO_PROGRESSIVE_ORDER_REVERSED, 8, RANDO_START_WEAPONS_RANDOM_ITEM},
        {"everything, only metal detector", POOL_EXTENDED_ALL, RANDO_KEEP_BOOTS, 1,
         RANDO_VENDOR_LOGIC_METAL_DETECTOR, RANDO_PROGRESSIVE_WEAPONS_PROGRESSIVE,
         RANDO_PROGRESSIVE_ORDER_FORWARD, RANDO_PROGRESSIVE_ORDER_FORWARD, 4, 0},
    };
    int gadget_starts = 0, worst = 0;
    long solved = 0;
    static rando_plan p;
    for (size_t k = 0; k < sizeof k_settings / sizeof k_settings[0]; ++k) {
        for (int d = 0; d <= DIFFICULTY_EXPERT; ++d) {
            for (long n = 0; n < seeds; ++n) {
                rando_settings s;
                memset(&s, 0, sizeof s);
                s.seed = (uint64_t)(first + n) * 0x9E3779B97Full + k * 131 + (uint64_t)d;
                s.pools = k_settings[k].pools;
                s.keep_start = 1;
                s.difficulty = (uint8_t)d;
                s.keep_gadgets = k_settings[k].keep;
                s.skill_points = k_settings[k].skill;
                s.vendor_logic = k_settings[k].vendor;
                s.progressive_weapons = k_settings[k].weapons;
                s.progressive_packs = k_settings[k].packs;
                s.progressive_nanotech = k_settings[k].nano;
                s.gold_pack = k_settings[k].gold;
                s.gold_progression = (uint8_t)(n & 1);
                s.random_start = (uint8_t)((n >> 1) & 1);
                s.start_weapons = k_settings[k].start;
                rando_settings_normalize(&s);
                if (rando_solve(&s, &p) != 0) {
                    char code[RANDO_CODE_SIZE];
                    rando_encode(&s, code);
                    fprintf(stderr, "%s: no placement for %s\n", k_settings[k].name, code);
                    exit(1);
                }
                check_plan(&p);
                if (s.vendor_logic == RANDO_VENDOR_LOGIC_METAL_DETECTOR) check_metal_detector(&p);
                gadget_starts += p.start_weapon.kind == REWARD_ITEM
                                 && (p.start_weapon.value == ITEM_SWINGSHOT
                                     || p.start_weapon.value == ITEM_METAL_DETECTOR
                                     || p.start_weapon.value == ITEM_HOLOGUISE
                                     || p.start_weapon.value == ITEM_PDA
                                     || p.start_weapon.value == ITEM_TRESPASSER
                                     || p.start_weapon.value == ITEM_HYDRODISPLACER);
                worst = p.attempts > worst ? p.attempts : worst;
                ++solved;
            }
        }
    }
    CHECK(gadget_starts > 0);

    // The spoiler log names the new rewards.
    rando_settings s;
    memset(&s, 0, sizeof s);
    s.seed = 77;
    s.pools = POOL_EXTENDED_ALL;
    s.keep_start = 1;
    s.skill_points = 1;
    s.progressive_packs = RANDO_PROGRESSIVE_ORDER_FORWARD;
    s.gold_pack = 8;
    CHECK(rando_solve(&s, &p) == 0);
    static char log[65536];
    rando_spoiler(&p, "test", log, sizeof log);
    CHECK(strstr(log, "Skill points\n") && strstr(log, "Progressive Pack") && strstr(log, "8 gold bolts")
          && strstr(log, "a bolt pack") && strstr(log, "Beatable."));

    printf("options: ok, %ld placements beatable, at most %d attempts\n", solved, worst);
    return 0;
}
