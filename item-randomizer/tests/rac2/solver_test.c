/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando's placement (src/rac2): every seed of every setting is beatable, the pool is the
 * shuffled places' own rewards (the starting weapons' swap aside), places that must not hold what
 * the way on needs never do, a seed places the same way twice, its code reads back, and the
 * table holds together. With Shuffle coordinates a game starts with three of APRac2's starting
 * planets' coordinates, and every planet's coordinates are somewhere. The places are APRac2's 152
 * locations, and three Hypnomatic Parts had open the need R2_PARTS. Arguments: how many seeds per setting (default 300) and the first seed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rando2.h"

static int s_failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond);                             \
            ++s_failures;                                                                          \
        }                                                                                          \
    } while (0)

static int find(const char* name) {
    for (size_t i = 0; i < r2_location_count; ++i) {
        if (strcmp(r2_locations[i].name, name) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static int keyed_by_item(int kind) {
    return kind == R2K_GIVE || kind == R2K_DIRECT || kind == R2K_FIXED
           || kind == R2K_MEGACORP || kind == R2K_GADGETRON;
}

static void tables(void) {
    CHECK(r2_location_count <= R2_MAX_LOCATIONS);
    int goals = 0, platinum = 0, megacorp = 0, gadgetron = 0, challenges = 0, coords = 0;
    int nanotech = 0, wrenches = 0, parts = 0, races = 0, arenas = 0;
    for (size_t i = 0; i < r2_location_count; ++i) {
        const r2_location* l = &r2_locations[i];
        goals += (l->flags & R2F_GOAL) != 0;
        platinum += l->kind == R2K_PLATINUM;
        megacorp += l->kind == R2K_MEGACORP;
        gadgetron += l->kind == R2K_GADGETRON;
        challenges += l->kind == R2K_CHALLENGE;
        coords += l->kind == R2K_COORD;
        nanotech += l->kind == R2K_NANOTECH;
        wrenches += l->kind == R2K_WRENCH;
        parts += l->kind == R2K_PART;
        races += l->kind == R2K_RACE;
        arenas += l->kind == R2K_ARENA;
        // A place on a planet needs that planet's coordinates (the tutorial's aside).
        for (int w = 0; w < l->ways; ++w) {
            CHECK(l->level == R2_ARANOS || (l->planets[w] & R2_PLANET(l->level)));
        }
        // A planet's coordinates are never behind themselves.
        for (int w = 0; l->kind == R2K_COORD && w < l->ways; ++w) {
            CHECK(!(l->planets[w] & R2_PLANET(l->key)));
        }
        CHECK(l->level < R2_LEVEL_COUNT);
        CHECK(l->ways >= 1 && l->ways <= R2_MAX_WAYS);
        // The same key twice would be two places for one give.
        for (size_t j = i + 1; j < r2_location_count; ++j) {
            const r2_location* m = &r2_locations[j];
            CHECK(!(keyed_by_item(l->kind) && keyed_by_item(m->kind) && l->key == m->key));
            CHECK(!(l->kind == m->kind && !keyed_by_item(l->kind) && l->kind != R2K_GOAL
                    && l->key == m->key));
        }
        // A place that needs its own item is never had.
        for (int w = 0; w < l->ways; ++w) {
            CHECK(l->vanilla.kind != R2R_ITEM || !(l->need[w] & R2_BIT(l->vanilla.value)));
        }
    }
    CHECK(goals == 1);
    CHECK(platinum == 40);
    CHECK(megacorp == 14);
    CHECK(gadgetron == 6);
    CHECK(challenges == 9);
    CHECK(coords == 20); /* 19 planets' (Oozla's is the start's) and the Ship Shack's */
    CHECK(nanotech == R2_NANOTECH_COUNT && wrenches == R2_WRENCH_COUNT && parts == R2_PART_COUNT);
    CHECK(races == 8 && arenas == 20); /* Barlow's and Joba's races 2 to 5; the arenas' 11 and 9 */
    CHECK(r2_location_count == 152); /* APRac2's locations, every one */
    // The Hypnotist needs the three parts, and no part needs them.
    const int hypnotist = find("Damosel: Hypnotist");
    CHECK(hypnotist >= 0 && (r2_locations[hypnotist].need[0] & R2_PARTS));
    for (size_t i = 0; i < r2_location_count; ++i) {
        for (int w = 0; r2_locations[i].kind == R2K_PART && w < r2_locations[i].ways; ++w) {
            CHECK(!(r2_locations[i].need[w] & R2_PARTS));
        }
    }

    // The rule ArchipelagoRAC2 changed from APRac2: the Jamming Array's bolt needs a jump too.
    const int jamming = find("Maktar: Jamming Array - Platinum Bolt");
    CHECK(jamming >= 0);
    if (jamming >= 0) {
        const r2_location* l = &r2_locations[jamming];
        CHECK(l->ways == 2);
        for (int w = 0; w < l->ways; ++w) {
            CHECK(l->need[w] & R2_BIT(R2_TRACTOR_BEAM));
            CHECK(l->need[w] & (R2_BIT(R2_HELI_PACK) | R2_BIT(R2_THRUSTER_PACK)));
        }
    }
    const int ryno = find("Barlow: Gadgetron Vendor - Weapon 5");
    const int zodiac = find("Aranos Prison: Megacorp Vendor - New Weapon 2");
    CHECK(ryno >= 0 && (r2_locations[ryno].flags & R2F_EXPENSIVE));
    CHECK(zodiac >= 0 && (r2_locations[zodiac].flags & R2F_EXPENSIVE));
}

static void one(const rando_settings* s) {
    r2_plan plan, again;
    char code[RANDO_CODE_SIZE];
    rando_settings back;

    if (r2_solve(s, &plan) != 0) {
        fprintf(stderr, "no placement: seed %llu pools %u rac2 %02X difficulty %u\n",
                (unsigned long long)s->seed, s->pools, s->rac2, s->difficulty);
        ++s_failures;
        return;
    }
    CHECK(r2_beatable(&plan, NULL));
    CHECK(r2_solve(s, &again) == 0 && memcmp(plan.reward, again.reward, sizeof plan.reward) == 0);

    const uint64_t progression = r2_progression_items();
    const uint32_t planets = r2_progression_planets();
#define SLOTS (R2_ITEM_COUNT + 8 + 32) /* items, the other kinds, then each planet's coordinates */
    int pool[SLOTS] = {0}, placed[SLOTS] = {0};
    for (size_t i = 0; i < r2_location_count; ++i) {
        const r2_location* l = &r2_locations[i];
        const r2_reward r = plan.reward[i];
        CHECK(plan.shuffled[i] == r2_location_shuffled(s, i));
        if (!plan.shuffled[i]) {
            CHECK(r.kind == l->vanilla.kind && r.value == l->vanilla.value);
            continue;
        }
        // The pool's: the Ship Shack's coordinates are Oozla's, a starting planet's a bolt pack.
        r2_reward v = l->vanilla;
        if (v.kind == R2R_COORD && v.value == R2_SHIP_SHACK) {
            v.value = R2_OOZLA;
        }
        if (v.kind == R2R_COORD && (plan.start_planets & R2_PLANET(v.value))) {
            v = (r2_reward){R2R_BOLTS, 0};
        }
        const int vk = v.kind == R2R_ITEM    ? v.value
                       : v.kind == R2R_COORD ? R2_ITEM_COUNT + 8 + v.value
                                             : R2_ITEM_COUNT + v.kind;
        const int rk = r.kind == R2R_ITEM    ? r.value
                       : r.kind == R2R_COORD ? R2_ITEM_COUNT + 8 + r.value
                                             : R2_ITEM_COUNT + r.kind;
        ++pool[vk];
        ++placed[rk];
        // What the way on needs, only where these settings let it be.
        if ((r.kind == R2R_ITEM && (progression & R2_BIT(r.value)))
            || (r.kind == R2R_COORD && (planets & R2_PLANET(r.value)))
            || (r.kind == R2R_PART && (progression & R2_PARTS))) {
            const int purchase = (l->flags & R2F_PRICEY) && s->difficulty == DIFFICULTY_RELAXED
                                 && !(l->flags & R2F_EXPENSIVE) && r.kind == R2R_ITEM;
            CHECK(r2_holds_progression(s, i) || purchase);
            CHECK(!(l->flags & R2F_EXPENSIVE) || s->difficulty == DIFFICULTY_EXPERT);
            CHECK(l->kind != R2K_PLATINUM || (s->rac2 & R2O_PLATINUM_PROGRESSION));
        }
    }
    // The pool is the places' own, a starting weapon's (or with the arenas a bolt pack's) swapped for a
    // tutorial weapon.
    for (int k = 0; k < SLOTS; ++k) {
        int expect = pool[k];
        for (int w = 0; w < 2; ++w) {
            if (plan.start[w] == k && pool[k] > 0 && k != R2_LANCER && k != R2_GRAVITY_BOMB) {
                --expect;
            }
        }
        if (k == R2_LANCER || k == R2_GRAVITY_BOMB) {
            CHECK(placed[k] <= expect + 1);
        } else if (k == R2_ITEM_COUNT + R2R_BOLTS && (s->rac2 & R2O_ARENAS)) {
            // With the arenas, a tutorial weapon with no starting weapon's slot takes a bolt pack's.
            CHECK(placed[k] <= expect && placed[k] + 2 >= expect);
        } else {
            CHECK(placed[k] == expect);
        }
    }
    CHECK(plan.start[0] != plan.start[1]);
    // The starting coordinates: Oozla's, or three of APRac2's starting planets'.
    if (s->rac2 & R2O_COORDS) {
        const uint32_t startable = R2_PLANET(1) | R2_PLANET(2) | R2_PLANET(3) | R2_PLANET(5)
                                   | R2_PLANET(6) | R2_PLANET(12);
        int n = 0;
        for (int b = 0; b < 32; ++b) {
            n += (plan.start_planets >> b) & 1u;
        }
        CHECK(n == 3 && (plan.start_planets & ~startable) == 0);
        // Every planet's coordinates are had: a start, or a place's.
        for (int level = 1; level <= R2_YEEDIL; ++level) {
            int found = (plan.start_planets & R2_PLANET(level)) != 0;
            for (size_t i = 0; i < r2_location_count; ++i) {
                found |= plan.reward[i].kind == R2R_COORD && plan.reward[i].value == level;
            }
            CHECK(found == 1);
        }
    } else {
        CHECK(plan.start_planets == R2_PLANET(R2_OOZLA));
    }
    if (r2_start_choice(s) == R2_START_VANILLA) {
        CHECK(plan.start[0] == R2_LANCER && plan.start[1] == R2_GRAVITY_BOMB);
    }

    rando_encode(&plan.settings, code);
    CHECK(code[0] == 'C' && code[3] == ':');
    CHECK(rando_decode(code, &back) && back.rac2_code && back.rac2 == plan.settings.rac2
          && back.seed == plan.settings.seed && back.difficulty == plan.settings.difficulty
          && back.pools == plan.settings.pools);
}

int main(int argc, char** argv) {
    const int seeds = argc > 1 ? atoi(argv[1]) : 300;
    const uint64_t first = argc > 2 ? strtoull(argv[2], NULL, 10) : 1;
    tables();

    static char spoiler[24576];
    size_t longest = 0;
    for (unsigned rac2 = 0; rac2 <= R2O_ALL; ++rac2) {
        // Mandatory items on platinum bolts means nothing without their shuffle.
        if ((rac2 & R2O_PLATINUM_PROGRESSION) && !(rac2 & R2O_PLATINUM)) {
            continue;
        }
        for (unsigned pools = 0; pools <= (POOL_GADGETS | POOL_WEAPONS); ++pools) {
            for (unsigned d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
                const int n = (rac2 == R2O_ALL || rac2 == 0) ? seeds : seeds / 10 + 1;
                for (int k = 0; k < n; ++k) {
                    rando_settings s;
                    memset(&s, 0, sizeof s);
                    s.seed = (first + (uint64_t)k * 7919u) & RANDO_SEED_MASK;
                    s.pools = (uint8_t)pools;
                    s.difficulty = (uint8_t)d;
                    s.rac2 = (uint16_t)rac2;
                    s.rac2_code = 1;
                    one(&s);
                    if (k == 0) {
                        r2_plan plan;
                        if (r2_solve(&s, &plan) == 0) {
                            const size_t len = r2_spoiler(&plan, "test", spoiler, sizeof spoiler);
                            longest = len > longest ? len : longest;
                        }
                    }
                }
            }
        }
    }
    printf("longest spoiler %zu bytes\n", longest);
    CHECK(longest < 18432); /* rac2.c's buffer is 24576 */
    if (s_failures) {
        fprintf(stderr, "%d failures\n", s_failures);
        return 1;
    }
    printf("rac2 solver: ok\n");
    return 0;
}
