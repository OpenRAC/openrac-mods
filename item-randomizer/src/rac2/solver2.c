/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: the placement (rando2.h), an assumed fill as Ratchet & Clank's (solver.c): the
 * items some place needs (r2_progression_items) are placed first, one at a time in a random
 * order, each in a random empty place a sweep reaches with every such item not yet placed, and
 * only where the settings let that place hold one; the others fill what is left at random. The
 * result is played through from the start, and a fill that does not reach the goal and every
 * shuffled place is tried again.
 *
 * Which places may hold what the way on needs (r2_holds_progression), by Logic:
 *   - Relaxed: no purchase (the vendors' slots, the Hypnotist), nothing Expensive; but an item the
 *     game sells (the Spiderbot Glove, the Hypnomatic) may still be at another purchase.
 *   - Standard: purchases, but not the RYNO II's and the Zodiac's slots (APRac2's Exclude Very
 *     Expensive Items, which is part of Logic here).
 *   - Expert: every place.
 * A platinum bolt's place holds one only with Mandatory items on platinum bolts.
 *
 * The places are APRac2's locations and the pool is APRac2's: what the shuffled places give in
 * the game, Nanotech Boosts, OmniWrench upgrades and Hypnomatic Parts among them (those places are
 * shuffled in every seed, as APRac2 has them). A game starts with its two starting weapons; where
 * a starting weapon is also in the pool, the Lancer or the Gravity Bomb the player did not start
 * with takes its place there. Three Hypnomatic Parts had are the need R2_PARTS.
 *
 * Coordinates: a game starts with Oozla's (the tutorial's end gives them). With Shuffle coordinates
 * it starts with three random planets' of APRac2's starting planets instead; Oozla's coordinates
 * join the pool in the Ship Shack's place (Notak's telescreen; the Ship Shack is the start), and a
 * starting planet's coordinates in the pool are a bolt pack.
 */
#include <stdio.h>
#include <string.h>

#include "rando2.h"

#define MAX_ATTEMPTS 20000

typedef struct r2_sweep {
    uint64_t items;
    uint32_t planets;
    int parts;
    uint8_t had[R2_MAX_LOCATIONS];
} r2_sweep;

/* "RAC2" and the table's version, so that a seed places differently here than in Ratchet &
 * Clank, and differently than in the item randomizer's Going Commando before 2.7. */
#define STREAM_GAME 0x5241433204000000ull

/* APRac2's starting planets (STARTABLE_COORDS): Oozla, Maktar Nebula, Endako, Feltzin System,
 * Notak, Todano. */
static const uint8_t k_startable[] = {1, 2, 3, 5, 6, 12};
#define START_PLANETS 3

uint64_t r2_progression_items(void) {
    uint64_t all = 0;
    for (size_t i = 0; i < r2_location_count; ++i) {
        for (int w = 0; w < r2_locations[i].ways; ++w) {
            all |= r2_locations[i].need[w];
        }
    }
    return all;
}

uint32_t r2_progression_planets(void) {
    uint32_t all = 0;
    for (size_t i = 0; i < r2_location_count; ++i) {
        for (int w = 0; w < r2_locations[i].ways; ++w) {
            all |= r2_locations[i].planets[w];
        }
    }
    return all;
}

/* Whether r is something some place needs (the table's, worked out once). */
static int progression(r2_reward r) {
    static uint64_t s_items;
    static uint32_t s_planets;
    static int s_known;
    if (!s_known) {
        s_items = r2_progression_items();
        s_planets = r2_progression_planets();
        s_known = 1;
    }
    return (r.kind == R2R_ITEM && (s_items & R2_BIT(r.value)))
           || (r.kind == R2R_COORD && r.value < 32 && (s_planets & R2_PLANET(r.value)))
           || (r.kind == R2R_PART && (s_items & R2_PARTS));
}

static int is_weapon(int item) {
    for (size_t i = 0; i < r2_start_weapon_count; ++i) {
        if (r2_start_weapons[i].item == item) {
            return 1;
        }
    }
    return 0;
}

/* Whether place i is in the game with these settings (the extra challenges, races and arenas only
 * with theirs). */
static int active(const rando_settings* s, size_t i) {
    const int kind = r2_locations[i].kind;
    return (kind != R2K_CHALLENGE || (s->rac2 & R2O_CHALLENGES) != 0)
           && (kind != R2K_RACE || (s->rac2 & R2O_RACES) != 0)
           && (kind != R2K_ARENA || (s->rac2 & R2O_ARENAS) != 0);
}

int r2_location_shuffled(const rando_settings* s, size_t i) {
    const r2_location* l = &r2_locations[i];
    switch (l->kind) {
        case R2K_GIVE:
        case R2K_DIRECT:
            return (s->pools & (is_weapon(l->vanilla.value) ? POOL_WEAPONS : POOL_GADGETS)) != 0;
        case R2K_PLATINUM:
            return (s->rac2 & R2O_PLATINUM) != 0;
        case R2K_MEGACORP:
            return (s->rac2 & R2O_MEGACORP) != 0;
        case R2K_GADGETRON:
            return (s->rac2 & R2O_GADGETRON) != 0;
        case R2K_CHALLENGE:
            return (s->rac2 & R2O_CHALLENGES) != 0;
        case R2K_RACE:
            return (s->rac2 & R2O_RACES) != 0;
        case R2K_ARENA:
            return (s->rac2 & R2O_ARENAS) != 0;
        case R2K_COORD:
            return (s->rac2 & R2O_COORDS) != 0;
        case R2K_NANOTECH:
        case R2K_WRENCH:
        case R2K_PART:
            return 1;
        default:
            return 0;
    }
}

/* Whether place i may hold an item the way on needs, from_purchase when that item is one the
 * game sells (Relaxed keeps the rest out of purchases, but a purchase's own item stays one). */
static int holds(const rando_settings* s, size_t i, int from_purchase) {
    const r2_location* l = &r2_locations[i];
    if (!r2_location_shuffled(s, i)) {
        return 0;
    }
    if ((l->flags & R2F_PRICEY) && s->difficulty == DIFFICULTY_RELAXED && !from_purchase) {
        return 0;
    }
    if ((l->flags & R2F_EXPENSIVE) && s->difficulty != DIFFICULTY_EXPERT) {
        return 0;
    }
    if (l->kind == R2K_PLATINUM && !(s->rac2 & R2O_PLATINUM_PROGRESSION)) {
        return 0;
    }
    return 1;
}

int r2_holds_progression(const rando_settings* s, size_t i) {
    return holds(s, i, 0);
}

/* Whether the game sells item at a place these settings shuffle. */
static int sold(const rando_settings* s, int item) {
    for (size_t i = 0; i < r2_location_count; ++i) {
        const r2_location* l = &r2_locations[i];
        if ((l->flags & R2F_PRICEY) && l->vanilla.kind == R2R_ITEM && l->vanilla.value == item
            && r2_location_shuffled(s, i)) {
            return 1;
        }
    }
    return 0;
}

static int reachable(const rando_settings* s, const r2_sweep* w, size_t i) {
    const r2_location* l = &r2_locations[i];
    if (!active(s, i)) {
        return 0;
    }
    for (int k = 0; k < l->ways; ++k) {
        if ((l->need[k] & ~w->items) == 0 && (l->planets[k] & ~w->planets) == 0) {
            return 1;
        }
    }
    return 0;
}

static void gain(r2_sweep* w, r2_reward r) {
    if (r.kind == R2R_ITEM && r.value < R2_ITEM_COUNT) {
        w->items |= R2_BIT(r.value);
    } else if (r.kind == R2R_COORD && r.value < 32) {
        w->planets |= R2_PLANET(r.value);
    } else if (r.kind == R2R_PART && ++w->parts >= R2_PART_COUNT) {
        w->items |= R2_PARTS;
    }
}

/* Plays on from w until nothing more is reached. Returns whether the goal was reached. */
static int play(const rando_settings* s, r2_sweep* w, const r2_reward* reward) {
    int goal = 0;
    for (int more = 1; more;) {
        more = 0;
        for (size_t i = 0; i < r2_location_count; ++i) {
            if (w->had[i] || !reachable(s, w, i)) {
                continue;
            }
            w->had[i] = 1;
            more = 1;
            if (r2_locations[i].flags & R2F_GOAL) {
                goal = 1;
            }
            gain(w, reward[i]);
        }
    }
    return goal;
}

int r2_beatable(const r2_plan* plan, int* spheres) {
    const rando_settings* s = &plan->settings;
    r2_sweep w;
    memset(&w, 0, sizeof w);
    w.planets = plan->start_planets;
    // With the arenas, the starting weapons are had from the start (their Heavy Lancer and Mini-Nuke
    // challenges need the Lancer and the Gravity Bomb). Without, as before 2.9, so a code places as
    // it did.
    for (int k = 0; (s->rac2 & R2O_ARENAS) && k < 2; ++k) {
        if (plan->start[k] > 0 && plan->start[k] < R2_ITEM_COUNT) {
            w.items |= R2_BIT(plan->start[k]);
        }
    }
    int goal = 0;

    for (size_t i = 0; spheres != NULL && i < r2_location_count; ++i) {
        spheres[i] = -1;
    }

    for (int sphere = 0;; ++sphere) {
        r2_sweep gained;
        memset(&gained, 0, sizeof gained);
        int any = 0;
        for (size_t i = 0; i < r2_location_count; ++i) {
            if (w.had[i] || !reachable(s, &w, i)) {
                continue;
            }
            w.had[i] = 1;
            any = 1;
            if (spheres != NULL) {
                spheres[i] = sphere;
            }
            if (r2_locations[i].flags & R2F_GOAL) {
                goal = 1;
            }
            gain(&gained, plan->reward[i]);
        }
        if (!any) {
            break;
        }
        w.items |= gained.items;
        w.planets |= gained.planets;
        w.parts += gained.parts;
        if (w.parts >= R2_PART_COUNT) {
            w.items |= R2_PARTS;
        }
    }

    // Every shuffled place must be had by the end too: nothing is behind itself.
    for (size_t i = 0; i < r2_location_count; ++i) {
        if (plan->shuffled[i] && !w.had[i]) {
            return 0;
        }
    }
    return goal;
}

/* The two starting weapons for the choice. */
static void pick_start(const rando_settings* s, r2_plan* plan, rando_rng* rng) {
    const int choice = r2_start_choice(s);
    uint8_t pool[32];
    size_t n = 0;

    plan->start[0] = R2_LANCER;
    plan->start[1] = R2_GRAVITY_BOMB;
    if (choice == R2_START_VANILLA) {
        return;
    }
    for (size_t i = 0; i < r2_start_weapon_count; ++i) {
        const int power = r2_start_weapons[i].power;
        if ((choice == R2_START_BALANCED && power <= 5) || (choice == R2_START_NON_BROKEN && power < 10)
            || choice == R2_START_UNRESTRICTED) {
            pool[n++] = r2_start_weapons[i].item;
        }
    }
    const size_t a = rando_below(rng, (uint32_t)n);
    size_t b = rando_below(rng, (uint32_t)(n - 1));
    if (b >= a) {
        ++b;
    }
    plan->start[0] = pool[a];
    plan->start[1] = pool[b];
}

/* The coordinates a game starts with. */
static uint32_t pick_planets(const rando_settings* s, rando_rng* rng) {
    if (!(s->rac2 & R2O_COORDS)) {
        return R2_PLANET(R2_OOZLA);
    }
    uint8_t left[sizeof k_startable];
    memcpy(left, k_startable, sizeof left);
    uint32_t planets = 0;
    for (uint32_t n = (uint32_t)sizeof left, k = 0; k < START_PLANETS; ++k, --n) {
        const uint32_t at = rando_below(rng, n);
        planets |= R2_PLANET(left[at]);
        left[at] = left[n - 1];
    }
    return planets;
}

/* One fill; 0 when it holds. */
static int fill(const rando_settings* s, r2_plan* plan, rando_rng* rng) {
    r2_reward pool[R2_MAX_LOCATIONS];
    size_t count = 0;
    pick_start(s, plan, rng);
    plan->start_planets = pick_planets(s, rng);

    for (size_t i = 0; i < r2_location_count; ++i) {
        const r2_location* l = &r2_locations[i];
        plan->shuffled[i] = (uint8_t)r2_location_shuffled(s, i);
        plan->reward[i] = plan->shuffled[i] ? (r2_reward){R2R_NONE, 0} : l->vanilla;
        if (plan->shuffled[i]) {
            r2_reward r = l->vanilla;
            if (r.kind == R2R_COORD && r.value == R2_SHIP_SHACK) {
                r.value = R2_OOZLA; /* the Ship Shack is the start; Oozla's has no place */
            }
            if (r.kind == R2R_COORD && r.value < 32 && (plan->start_planets & R2_PLANET(r.value))) {
                r = (r2_reward){R2R_BOLTS, 0};
            }
            pool[count++] = r;
        }
    }

    // A starting weapon the pool also has: the tutorial weapon not started with comes there.
    uint8_t freed[2];
    size_t frees = 0;
    if (plan->start[0] != R2_LANCER && plan->start[1] != R2_LANCER) {
        freed[frees++] = R2_LANCER;
    }
    if (plan->start[0] != R2_GRAVITY_BOMB && plan->start[1] != R2_GRAVITY_BOMB) {
        freed[frees++] = R2_GRAVITY_BOMB;
    }
    for (int k = 0; k < 2 && frees > 0; ++k) {
        const int weapon = plan->start[k];
        if (weapon == R2_LANCER || weapon == R2_GRAVITY_BOMB) {
            continue;
        }
        for (size_t p = 0; p < count; ++p) {
            if (pool[p].kind == R2R_ITEM && pool[p].value == weapon) {
                pool[p].value = freed[--frees];
                break;
            }
        }
    }
    // With the arenas, a tutorial weapon with no starting weapon's slot to take (that weapon not in
    // the pool): a bolt pack's, so it is still somewhere (their Heavy Lancer and Mini-Nuke
    // challenges need it).
    for (size_t p = count; (s->rac2 & R2O_ARENAS) && p > 0 && frees > 0; --p) {
        if (pool[p - 1].kind == R2R_BOLTS) {
            pool[p - 1] = (r2_reward){R2R_ITEM, freed[--frees]};
        }
    }

    for (size_t i = count; i > 1; --i) {
        const size_t j = rando_below(rng, (uint32_t)i);
        const r2_reward t = pool[i - 1];
        pool[i - 1] = pool[j];
        pool[j] = t;
    }

    r2_reward first[R2_MAX_LOCATIONS], later[R2_MAX_LOCATIONS];
    size_t firsts = 0, laters = 0;
    for (size_t i = 0; i < count; ++i) {
        if (progression(pool[i])) {
            first[firsts++] = pool[i];
        } else {
            later[laters++] = pool[i];
        }
    }

    uint8_t taken[R2_MAX_LOCATIONS] = {0};
    for (size_t p = 0; p < firsts; ++p) {
        r2_sweep w;
        memset(&w, 0, sizeof w);
        w.items = R2_BIT(plan->start[0]) | R2_BIT(plan->start[1]);
        w.planets = plan->start_planets;
        for (size_t q = p + 1; q < firsts; ++q) {
            gain(&w, first[q]);
        }
        play(s, &w, plan->reward);

        size_t open[R2_MAX_LOCATIONS];
        size_t opens = 0;
        for (size_t i = 0; i < r2_location_count; ++i) {
            if (plan->shuffled[i] && !taken[i] && w.had[i]
                && holds(s, i, first[p].kind == R2R_ITEM && sold(s, first[p].value))) {
                open[opens++] = i;
            }
        }
        if (opens == 0) {
            return -1;
        }
        const size_t at = open[rando_below(rng, (uint32_t)opens)];
        plan->reward[at] = first[p];
        taken[at] = 1;
    }

    for (size_t p = 0; p < laters; ++p) {
        size_t open[R2_MAX_LOCATIONS];
        size_t opens = 0;
        for (size_t i = 0; i < r2_location_count; ++i) {
            if (plan->shuffled[i] && !taken[i]) {
                open[opens++] = i;
            }
        }
        if (opens == 0) {
            return -1;
        }
        const size_t at = open[rando_below(rng, (uint32_t)opens)];
        plan->reward[at] = later[p];
        taken[at] = 1;
    }

    return r2_beatable(plan, NULL) ? 0 : -1;
}

int r2_solve(const rando_settings* s, r2_plan* plan) {
    memset(plan, 0, sizeof *plan);
    plan->settings = *s;
    plan->settings.rac2_code = 1;
    plan->settings.rac2 &= R2O_ALL;
    plan->settings.pools &= (uint8_t)(POOL_GADGETS | POOL_WEAPONS);
    const rando_settings* p = &plan->settings;
    rando_rng rng = {p->seed ^ STREAM_GAME ^ ((uint64_t)p->pools << 40)
                     ^ ((uint64_t)p->difficulty << 48) ^ ((uint64_t)p->rac2 << 52)};

    for (int attempt = 1; attempt <= MAX_ATTEMPTS; ++attempt) {
        if (fill(p, plan, &rng) == 0) {
            plan->attempts = attempt;
            return 0;
        }
    }
    return -1;
}

/* ---- the spoiler log ---- */

typedef struct r2_out {
    char* out;
    size_t size;
    size_t length;
} r2_out;

static void put(r2_out* o, const char* text) {
    const size_t n = strlen(text);
    if (o->length < o->size) {
        const size_t room = o->size - o->length - 1;
        memcpy(o->out + o->length, text, n < room ? n : room);
        o->out[o->length + (n < room ? n : room)] = '\0';
    }
    o->length += n;
}

size_t r2_spoiler(const r2_plan* plan, const char* mod_version, char* out, size_t size) {
    static const char* const k_starts[] = {"vanilla", "balanced", "non-broken", "unrestricted"};
    const rando_settings* s = &plan->settings;
    r2_out o = {out, size, 0};
    char line[224], code[RANDO_CODE_SIZE], reward[48];

    if (size > 0) {
        out[0] = '\0';
    }

    rando_encode(s, code);
    snprintf(line, sizeof line,
             "Going Commando item randomizer %s\nSeed code: %s\nLogic: %s\n"
             "Shuffled: %s%s%s%s%s%s%s%s%s\nStarting weapons (%s): %s, %s\n",
             mod_version, code, rando_difficulty_name(s->difficulty),
             (s->pools & POOL_GADGETS) ? "gadgets " : "", (s->pools & POOL_WEAPONS) ? "weapons " : "",
             (s->rac2 & R2O_PLATINUM) ? "platinum-bolts " : "",
             (s->rac2 & R2O_MEGACORP) ? "megacorp-vendor " : "",
             (s->rac2 & R2O_GADGETRON) ? "gadgetron-vendor " : "",
             (s->rac2 & R2O_CHALLENGES) ? "spaceship-challenges " : "",
             (s->rac2 & R2O_RACES) ? "hoverbike-races " : "",
             (s->rac2 & R2O_ARENAS) ? "arena-challenges " : "",
             (s->rac2 & R2O_COORDS) ? "coordinates" : "",
             k_starts[r2_start_choice(s)], r2_item_name(plan->start[0]), r2_item_name(plan->start[1]));
    put(&o, line);
    if (s->rac2 & R2O_PLATINUM) {
        put(&o, (s->rac2 & R2O_PLATINUM_PROGRESSION) ? "Platinum bolts may hold what the way on needs\n"
                                                     : "Platinum bolts never hold what the way on needs\n");
    }
    put(&o, "Starting coordinates:");
    for (int level = 0; level < 32; ++level) {
        if (plan->start_planets & R2_PLANET(level)) {
            snprintf(line, sizeof line, " %s", r2_level_name(level));
            put(&o, line);
        }
    }
    put(&o, (s->rac2 & R2O_COORDS) ? " (the game starts at the Ship Shack)\n" : "\n");
    put(&o, "\nWhere everything is:\n");

    for (size_t i = 0; i < r2_location_count; ++i) {
        if (!plan->shuffled[i]) {
            continue;
        }
        r2_reward_name(plan->reward[i], reward, sizeof reward);
        snprintf(line, sizeof line, "  %-56s %s\n", r2_locations[i].name, reward);
        put(&o, line);
    }

    int spheres[R2_MAX_LOCATIONS];
    r2_beatable(plan, spheres);
    put(&o, "\nA way through (each step needs only what came before):\n");

    for (int sphere = 0; sphere < R2_MAX_LOCATIONS; ++sphere) {
        for (size_t i = 0; i < r2_location_count; ++i) {
            const int goal = (r2_locations[i].flags & R2F_GOAL) != 0;
            const r2_reward r = plan->reward[i];
            const int useful = progression(r);
            if (spheres[i] != sphere || !(goal || (plan->shuffled[i] && useful))) {
                continue;
            }
            r2_reward_name(r, reward, sizeof reward);
            snprintf(line, sizeof line, "  %d. %s: %s\n", sphere + 1, r2_locations[i].name,
                     goal ? "the end" : reward);
            put(&o, line);
        }
    }
    return o.length;
}
