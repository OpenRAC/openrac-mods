/* SPDX-License-Identifier: GPL-3.0-or-later
 * The item randomizer's solver (src/solver.c) and its tables (src/logic.c):
 *
 *   - the tables hold together: each key once, the goal there, the game's own placement beatable
 *     at every difficulty (the requirements describe a game that can be finished);
 *   - every seed of every setting is solved and beatable, the same seed gives the same placement,
 *     a placement only moves the rewards of the shuffled locations among them, and progression
 *     rewards keep out of what a difficulty keeps them out of;
 *   - one fixed seed's placement is a fixed hash: the same on every system (CI runs it on macOS,
 *     Linux and Windows); its hash is pinned from this implementation, so a change to the tables
 *     or the fill shows up here.
 *
 *   solver_test [COUNT [FIRST]]   COUNT seeds from FIRST for each setting (default 200 from 0)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rando.h"

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c);                                \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

static int is_progression(rando_reward r) {
    return r.kind == REWARD_PLANET
           || (r.kind == REWARD_ITEM && (rando_progression_items & BIT(r.value)) != 0);
}

/* Items the game's hints ask for: required except on expert (logic.c's soft). */
static uint64_t soft(int d, uint64_t items) { return d == DIFFICULTY_EXPERT ? 0 : items; }

static uint64_t plan_hash(const rando_plan* p) {
    uint64_t h = 0xCBF29CE484222325ull;

    for (size_t i = 0; i < rando_location_count; ++i) {
        if(rando_locations[i].kind==LOC_GOLD_CASE && !p->shuffled[i])continue;
        if (p->settings.legacy_items && rando_locations[i].kind==LOC_SPECIAL && rando_locations[i].key!=5) continue;
        h = (h ^ (uint64_t)(p->reward[i].kind * 256u + p->reward[i].value)) * 0x100000001B3ull;
    }

    return h;
}

static void check_tables(void) {
    CHECK(rando_location_count <= RANDO_MAX_LOCATIONS);
    int goals = 0;

    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_location* a = &rando_locations[i];
        CHECK(a->name != NULL && a->level < LEVEL_COUNT);
        for (int d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
            const uint64_t heli = BIT(ITEM_HELI_PACK), swing = BIT(ITEM_SWINGSHOT);
            if (!strcmp(a->name, "Kalebo III: the Gadgetron CEO's race"))
                CHECK(rando_requirement(d, i) == (BIT(ITEM_HOVERBOARD) | BIT(ITEM_GRINDBOOTS) | heli | swing));
            if (!strcmp(a->name, "Kalebo III: the help desk"))
                CHECK(rando_requirement(d, i) == (BIT(ITEM_GRINDBOOTS) | swing));
            if (!strcmp(a->name, "Drek's Fleet: the infobot"))
                CHECK(rando_requirement(d, i) == (BIT(ITEM_MAGNEBOOTS) | BIT(ITEM_PILOTS_HELMET) | swing
                    | BIT(ITEM_HOLOGUISE)));
            if (!strcmp(a->name, "Drek's Fleet: the CodeBot"))
                CHECK(rando_requirement(d, i) == (BIT(ITEM_HYDRO_PACK) | BIT(ITEM_O2_MASK)));
            if (!strcmp(a->name, "Quartu: the Bolt Grabber's pickup"))
                CHECK(rando_requirement(d, i) == (BIT(ITEM_HYDRO_PACK) | BIT(ITEM_O2_MASK)));
            if (!strcmp(a->name, "Veldin (return): Drek"))
                CHECK(rando_requirement(d, i) == (BIT(ITEM_MAGNEBOOTS) | BIT(ITEM_TRESPASSER)
                    | BIT(ITEM_HYDRODISPLACER) | BIT(ITEM_THRUSTER_PACK) | swing
                    | (d == DIFFICULTY_EXPERT ? 0 : BIT(ITEM_O2_MASK))));
        }

        for (int d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
            if (!strcmp(a->name, "Oltanis: the PDA's seller")) CHECK(rando_requirement(d, i) == (BIT(ITEM_MAGNEBOOTS) | (d == DIFFICULTY_RELAXED ? BIT(ITEM_HELI_PACK) : 0)));
            if (!strcmp(a->name, "Rilgar: the bouncer, the coordinates of Umbris")) CHECK(rando_requirement(d, i) == (BIT(ITEM_HELI_PACK) | BIT(ITEM_SWINGSHOT) | (d == DIFFICULTY_RELAXED ? BIT(ITEM_HYDRODISPLACER) : 0)));
            if (!strcmp(a->name, "Oltanis: the Morph-o-Ray's pickup")) CHECK(rando_requirement(d, i) == (BIT(ITEM_SWINGSHOT)));
            if (!strcmp(a->name, "Oltanis: Sam, the coordinates of Quartu")) CHECK(rando_requirement(d, i) == (BIT(ITEM_GRINDBOOTS) | BIT(ITEM_SWINGSHOT)));
            if (!strcmp(a->name, "Quartu: the Bolt Grabber's pickup")) CHECK(rando_requirement(d, i) == (BIT(ITEM_HYDRO_PACK) | BIT(ITEM_O2_MASK)));
            if (!strcmp(a->name, "Quartu: the scientist, the coordinates of Kalebo III")) CHECK(rando_requirement(d, i) == (BIT(ITEM_SWINGSHOT)));
            if (!strcmp(a->name, "Quartu: in disguise, the coordinates of Drek's Fleet")) CHECK(rando_requirement(d, i) == (BIT(ITEM_HOLOGUISE) | BIT(ITEM_THRUSTER_PACK) | BIT(ITEM_HELI_PACK) | BIT(ITEM_SWINGSHOT) | soft(d, BIT(ITEM_HYDRO_PACK))));
        }

        for (int d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
            if (!strcmp(a->name, "Hoven: the coordinates of Gemlik")) {
                const uint64_t expected = BIT(ITEM_HELI_PACK)
                    | soft(d, BIT(ITEM_DEVASTATOR) | BIT(ITEM_HYDRO_PACK));
                CHECK(rando_requirement(d, i) == expected);
            }
            if (!strcmp(a->name, "Hoven: the Foreman's Raritanium")) {
                CHECK(rando_requirement(d, i) == (BIT(ITEM_HELI_PACK) | BIT(ITEM_SWINGSHOT)
                    | soft(d, BIT(ITEM_HYDRO_PACK))));
            }
            if (!strcmp(a->name, "Gemlik: the coordinates of Oltanis")) {
                CHECK(rando_requirement(d, i) & BIT(ITEM_TRESPASSER));
                CHECK(!(rando_requirement(d, i) & BIT(ITEM_PILOTS_HELMET)));
            }
        }

        if (!strcmp(a->name, "Aridia: gold bolt 3")) {
            for (int d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
                CHECK(rando_requirement(d, i) & BIT(ITEM_MAGNEBOOTS));
            }
        }
        if (!strcmp(a->name, "Novalis: gold bolt 2")) {
            for (int d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
                CHECK(rando_requirement(d, i) & BIT(ITEM_HYDRO_PACK));
            }
        }
        if (!strcmp(a->name, "Hoven: gold bolt 2")) {
            for (int d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
                CHECK(rando_requirement(d, i) & BIT(ITEM_HYDRODISPLACER));
            }
        }
        goals += (a->flags & LOCF_GOAL) != 0;
        CHECK((a->kind == LOC_FIXED) == (a->pool == 0));

        if (a->kind == LOC_GIVE || a->kind == LOC_VENDOR || a->kind == LOC_START) {
            CHECK(
                a->vanilla.kind == REWARD_ITEM && a->vanilla.value == a->key
                && a->key < RANDO_ITEM_COUNT
            );
        }

        if (a->kind == LOC_INFOBOT) {
            CHECK(a->vanilla.kind == REWARD_PLANET && a->key < 16);
        }

        if (a->kind == LOC_GOLD) {
            CHECK(a->vanilla.kind == REWARD_GOLD_BOLT && a->key < 4);
        }
        /* Each key once: one location per item id, per infobot slot, per gold bolt. */

        for (size_t j = i + 1; j < rando_location_count; ++j) {
            const rando_location* b = &rando_locations[j];
            /* Currency repeats; every distinct inventory/coordinate reward appears once. */
            if (a->vanilla.kind != REWARD_NONE && a->vanilla.kind != REWARD_GOLD_BOLT) {
                CHECK(a->vanilla.kind != b->vanilla.kind || a->vanilla.value != b->vanilla.value);
            }

            if (a->kind == LOC_FIXED || b->kind == LOC_FIXED) {
                continue;
            }

            const int items = a->kind <= LOC_START && b->kind <= LOC_START;
            CHECK(!(items && a->key == b->key));
            CHECK(
                !(a->kind == b->kind && a->kind >= LOC_INFOBOT && a->level == b->level
                  && a->key == b->key)
            );
        }
        /* No location needs what it gives. */

        if (a->vanilla.kind == REWARD_ITEM) {
            CHECK((a->hard & BIT(a->vanilla.value)) == 0);
        }
    }

    CHECK(goals == 1);
    int gold = 0;

    for (size_t i = 0; i < rando_location_count; ++i) {
        gold += rando_locations[i].kind == LOC_GOLD;
    }

    CHECK(gold == 40);

    /* The game's own placement, at every difficulty, can be finished. */

    for (int d = 0; d <= DIFFICULTY_EXPERT; ++d) {
        rando_plan p;
        memset(&p, 0, sizeof p);
        p.settings.difficulty = (uint8_t)d;

        for (size_t i = 0; i < rando_location_count; ++i) {
            p.reward[i] = rando_locations[i].vanilla;
        }

        int spheres[RANDO_MAX_LOCATIONS];
        const int beatable = rando_beatable(&p, spheres);

        for (size_t i = 0; i < rando_location_count; ++i) {
            if (spheres[i] < 0) {
                fprintf(
                    stderr,
                    "%s: never reached in the game's own placement (%s)\n",
                    rando_locations[i].name,
                    rando_difficulty_name(d)
                );
            }
        }

        for (size_t i = 0; i < rando_location_count; ++i) {
            CHECK(spheres[i] >= 0);
        }

        CHECK(beatable);
    }
}

static void check_plan(const rando_settings* s, const rando_plan* p) {
    CHECK(rando_beatable(p, NULL));
    /* The shuffled locations' rewards are their vanilla rewards, moved; the rest are as the game has them. */
    int count[REWARD_SPECIAL + 1][64];
    memset(count, 0, sizeof count);

    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_location* l = &rando_locations[i];
        CHECK(p->shuffled[i] == rando_location_shuffled(s, l));

        if (!p->shuffled[i]) {
            CHECK((l->kind==LOC_GOLD_CASE && p->reward[i].kind==REWARD_NONE)
                || (p->reward[i].kind == l->vanilla.kind && p->reward[i].value == l->vanilla.value));
            continue;
        }

        CHECK(p->reward[i].kind != REWARD_NONE);
        ++count[l->vanilla.kind][l->vanilla.value];
        --count[p->reward[i].kind][p->reward[i].value];
        /* Where each difficulty keeps progression out of. */

        if (is_progression(p->reward[i])) {
            CHECK(l->kind != LOC_GOLD);
            CHECK(
                s->difficulty == DIFFICULTY_EXPERT || !(l->flags & LOCF_COSTLY) || !p->shuffled[i]
            );
            CHECK(
                s->difficulty != DIFFICULTY_RELAXED || !(l->flags & LOCF_PRICEY) || !p->shuffled[i]
            );
        }
    }

    CHECK(rando_stranded(p) == 0);

    for (int k = 0; k <= REWARD_SPECIAL; ++k) {
        for (int v = 0; v < 64; ++v) {
            CHECK(count[k][v] == 0);
        }
    }
}

/* Hoven is already unlocked: the water obstacle still blocks Edwina.
 * Giving the Hydrodisplacer from an independent location must then open her check. */
static void check_edwina_water_route(void) {
    rando_plan p = {0};
    int edwina = -1, start = -1, provider = -1;
    int spheres[RANDO_MAX_LOCATIONS];
    for (size_t i = 0; i < rando_location_count; ++i) {
        p.reward[i] = rando_locations[i].vanilla;
        if (!strcmp(rando_locations[i].name, "Hoven: Edwina")) edwina = (int)i;
        if (rando_locations[i].kind == LOC_START) start = (int)i;
        if (!strcmp(rando_locations[i].name, "Novalis: the vendor's Pyrocitor")) provider = (int)i;
        if (p.reward[i].kind == REWARD_ITEM && (p.reward[i].value == ITEM_HYDRODISPLACER || p.reward[i].value == ITEM_SWINGSHOT))
            p.reward[i] = (rando_reward){REWARD_NONE, 0};
    }
    CHECK(edwina >= 0 && start >= 0 && provider >= 0);
    p.reward[start] = (rando_reward){REWARD_PLANET, LEVEL_HOVEN};
    for (int difficulty = DIFFICULTY_RELAXED; difficulty <= DIFFICULTY_EXPERT; ++difficulty) {
        p.settings.difficulty = (uint8_t)difficulty;
        p.reward[provider] = (rando_reward){REWARD_NONE, 0};
        rando_beatable(&p, spheres);
        CHECK(spheres[edwina] == -1);
        p.reward[provider] = (rando_reward){REWARD_ITEM, ITEM_HYDRODISPLACER};
        rando_beatable(&p, spheres);
        CHECK(spheres[edwina] >= 0);
    }
}

/* Unlocking Kerwan alone is sufficient to reach Helga. No Heli-Pack reward
 * exists anywhere in this plan, so inventory elsewhere cannot mask the rule. */
static void check_helga_without_heli_pack(void) {
    rando_plan p = {0};
    int helga = -1, start = -1;
    int spheres[RANDO_MAX_LOCATIONS];
    for (size_t i = 0; i < rando_location_count; ++i) {
        if (!strcmp(rando_locations[i].name, "Kerwan: Helga")) helga = (int)i;
        if (rando_locations[i].kind == LOC_START) start = (int)i;
    }
    CHECK(helga >= 0 && start >= 0);
    p.reward[start] = (rando_reward){REWARD_PLANET, LEVEL_KERWAN};
    for (int d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
        p.settings.difficulty = (uint8_t)d;
        rando_beatable(&p, spheres);
        CHECK(spheres[helga] >= 0);
    }
}

/* On expert, Eudora's warp-pad pickup requires Heli-Pack alone: no Swingshot or
 * Trespasser exists in this isolated playthrough (the others add the hinted Trespasser). */
static void check_eudora_warp_pad(void) {
    rando_plan p = {0};
    int pickup = -1, start = -1, provider = -1;
    int spheres[RANDO_MAX_LOCATIONS];
    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_location* l = &rando_locations[i];
        if (!strcmp(l->name, "Eudora: Suck Cannon Pickup")) pickup = (int)i;
        if (l->kind == LOC_START) start = (int)i;
        if (l->level == LEVEL_VELDIN && l->vanilla.kind == REWARD_PLANET
            && l->vanilla.value == LEVEL_NOVALIS) provider = (int)i;
    }
    CHECK(pickup >= 0 && start >= 0 && provider >= 0);
    p.reward[start] = (rando_reward){REWARD_PLANET, LEVEL_EUDORA};
    for (int d = DIFFICULTY_EXPERT; d <= DIFFICULTY_EXPERT; ++d) {
        p.settings.difficulty = (uint8_t)d;
        p.reward[provider] = (rando_reward){REWARD_NONE, 0};
        rando_beatable(&p, spheres);
        CHECK(spheres[pickup] == -1);
        p.reward[provider] = (rando_reward){REWARD_ITEM, ITEM_HELI_PACK};
        rando_beatable(&p, spheres);
        CHECK(spheres[pickup] >= 0);
    }
}

/* Isolate the three Rilgar routes, supplying only each route's required
 * inventory. Omitted gadgets have no reward anywhere in these plans. */
static void check_rilgar_routes(void) {
    const char* names[] = {"Rilgar: the shady salesman",
        "Rilgar: the bouncer, the coordinates of Umbris", "Rilgar: the Hoverboard race"};
    const int extra[] = {0, ITEM_SWINGSHOT, ITEM_HOVERBOARD};
    for (int route = 0; route < 3; ++route) {
        rando_plan p = {0};
        int target = -1, start = -1, heli = -1, supplier = -1, salesman = -1;
        int spheres[RANDO_MAX_LOCATIONS];
        for (size_t i = 0; i < rando_location_count; ++i) {
            const rando_location* l = &rando_locations[i];
            if (!strcmp(l->name, names[route])) target = (int)i;
            if (!strcmp(l->name, names[0])) salesman = (int)i;
            if (l->kind == LOC_START) start = (int)i;
            if (l->level == LEVEL_VELDIN && l->vanilla.kind == REWARD_PLANET
                && l->vanilla.value == LEVEL_NOVALIS) heli = (int)i;
            if (l->kind == LOC_VENDOR && l->key == ITEM_MINE_GLOVE) supplier = (int)i;
        }
        CHECK(target >= 0 && start >= 0 && heli >= 0 && supplier >= 0 && salesman >= 0);
        p.reward[start] = (rando_reward){REWARD_PLANET, LEVEL_RILGAR};
        if (extra[route]) p.reward[supplier] = (rando_reward){REWARD_ITEM, (uint8_t)extra[route]};
        /* Relaxed asks the bouncer for the Hydrodisplacer too; the salesman needs only the
         * Heli-Pack, so the route still opens with it. */
        if (route == 1) p.reward[salesman] = (rando_reward){REWARD_ITEM, ITEM_HYDRODISPLACER};
        for (int d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
            p.settings.difficulty = (uint8_t)d;
            p.reward[heli] = (rando_reward){REWARD_NONE, 0};
            rando_beatable(&p, spheres);
            CHECK(spheres[target] == -1);
            p.reward[heli] = (rando_reward){REWARD_ITEM, ITEM_HELI_PACK};
            rando_beatable(&p, spheres);
            CHECK(spheres[target] >= 0);
        }
    }
}

/* The Blarg Hydrodisplacer pickup needs Trespasser alone. */
static void check_blarg_hydrodisplacer_pickup(void) {
    rando_plan p = {0};
    int target = -1, start = -1, provider = -1;
    int spheres[RANDO_MAX_LOCATIONS];
    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_location* l = &rando_locations[i];
        if (!strcmp(l->name, "Blarg: the Hydrodisplacer's pickup")) target = (int)i;
        if (l->kind == LOC_START) start = (int)i;
        if (l->level == LEVEL_VELDIN && l->vanilla.kind == REWARD_PLANET
            && l->vanilla.value == LEVEL_NOVALIS) provider = (int)i;
    }
    CHECK(target >= 0 && start >= 0 && provider >= 0);
    p.reward[start] = (rando_reward){REWARD_PLANET, LEVEL_BLARG};
    for (int d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
        p.settings.difficulty = (uint8_t)d;
        p.reward[provider] = (rando_reward){REWARD_NONE, 0};
        rando_beatable(&p, spheres);
        CHECK(spheres[target] == -1);
        p.reward[provider] = (rando_reward){REWARD_ITEM, ITEM_TRESPASSER};
        rando_beatable(&p, spheres);
        CHECK(spheres[target] >= 0);
    }
}

/* Blarg's coordinate record (the NPC and its infobot are one check) is reachable with planet
 * access alone. No item rewards exist in this plan, including Heli-Pack and Swingshot. */
static void check_blarg_infobot_routes(void) {
    rando_plan p = {0};
    int start = -1, shuttle = -1;
    int spheres[RANDO_MAX_LOCATIONS];
    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_location* l = &rando_locations[i];
        if (l->kind == LOC_START) start = (int)i;
        if (!strcmp(l->name, "Blarg: the shuttle, the coordinates of Rilgar")) shuttle = (int)i;
    }
    CHECK(start >= 0 && shuttle >= 0);
    p.reward[start] = (rando_reward){REWARD_PLANET, LEVEL_BLARG};
    for (int d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
        p.settings.difficulty = (uint8_t)d;
        rando_beatable(&p, spheres);
        CHECK(spheres[shuttle] >= 0);
    }
}

/* On expert, isolated Batalia routes have only their one required gadget, or none
 * (the others add the hinted Grindboots). */
static void check_batalia_routes(void) {
    const char* names[] = {"Batalia: the turret's commando",
        "Batalia: the commando, the coordinates of Orxon",
        "Batalia: the deserter, the coordinates of Gaspar"};
    const int required[] = {ITEM_MAGNEBOOTS, 0, ITEM_GRINDBOOTS};
    for (int route = 0; route < 3; ++route) {
        rando_plan p = {0};
        int target = -1, start = -1, provider = -1;
        int spheres[RANDO_MAX_LOCATIONS];
        for (size_t i = 0; i < rando_location_count; ++i) {
            const rando_location* l = &rando_locations[i];
            if (!strcmp(l->name, names[route])) target = (int)i;
            if (l->kind == LOC_START) start = (int)i;
            if (l->level == LEVEL_VELDIN && l->vanilla.kind == REWARD_PLANET
                && l->vanilla.value == LEVEL_NOVALIS) provider = (int)i;
        }
        CHECK(target >= 0 && start >= 0 && provider >= 0);
        p.reward[start] = (rando_reward){REWARD_PLANET, LEVEL_BATALIA};
        for (int d = DIFFICULTY_EXPERT; d <= DIFFICULTY_EXPERT; ++d) {
            p.settings.difficulty = (uint8_t)d;
            p.reward[provider] = (rando_reward){REWARD_NONE, 0};
            rando_beatable(&p, spheres);
            CHECK((spheres[target] >= 0) == (required[route] == 0));
            if (required[route]) {
                p.reward[provider] = (rando_reward){REWARD_ITEM, (uint8_t)required[route]};
                rando_beatable(&p, spheres);
                CHECK(spheres[target] >= 0);
            }
        }
    }
}

/* Gaspar's helmet needs nothing but the planet (Panda291's RAC1 world: no Heli-Pack). */
static void check_gaspar_helmet_route(void) {
    rando_plan p = {0};
    int target = -1, start = -1, provider = -1;
    int spheres[RANDO_MAX_LOCATIONS];
    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_location* l = &rando_locations[i];
        if (!strcmp(l->name, "Gaspar: the Pilot's Helmet's pickup")) target = (int)i;
        if (l->kind == LOC_START) start = (int)i;
        if (l->level == LEVEL_VELDIN && l->vanilla.kind == REWARD_PLANET
            && l->vanilla.value == LEVEL_NOVALIS) provider = (int)i;
    }
    CHECK(target >= 0 && start >= 0 && provider >= 0);
    for (int d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
        p.settings.difficulty = (uint8_t)d;
        p.reward[start] = (rando_reward){REWARD_NONE, 0};
        p.reward[provider] = (rando_reward){REWARD_NONE, 0};
        rando_beatable(&p, spheres);
        CHECK(spheres[target] == -1);
        p.reward[start] = (rando_reward){REWARD_PLANET, LEVEL_GASPAR};
        rando_beatable(&p, spheres);
        CHECK(spheres[target] >= 0);
    }
}

/* Pokitaru routes omit Swingshot in both modern and legacy generation. */
static void check_pokitaru_routes(void) {
    const char* names[] = {"Pokitaru: Bob", "Pokitaru: the resort owner", "Pokitaru: the Persuader"};
    for (int legacy = 0; legacy <= 1; ++legacy) {
        for (int route = 0; route < 3; ++route) {
            rando_plan p = {0};
            int target = -1, start = -1, heli = -1, vendor = -1, bob = -1, novalis_vendor = -1;
            int spheres[RANDO_MAX_LOCATIONS];
            for (size_t i = 0; i < rando_location_count; ++i) {
                const rando_location* l = &rando_locations[i];
                if (!strcmp(l->name, names[route])) target = (int)i;
                if (l->kind == LOC_START) start = (int)i;
                if (l->level == LEVEL_VELDIN && l->vanilla.kind == REWARD_PLANET
                    && l->vanilla.value == LEVEL_NOVALIS) heli = (int)i;
                if (l->kind == LOC_VENDOR && l->key == ITEM_DECOY_GLOVE) vendor = (int)i;
                if (l->kind == LOC_VENDOR && l->key == ITEM_PYROCITOR) novalis_vendor = (int)i;
                if (!strcmp(l->name, "Pokitaru: Bob")) bob = (int)i;
            }
            CHECK(target >= 0 && start >= 0 && heli >= 0 && vendor >= 0 && bob >= 0
                  && novalis_vendor >= 0);
            p.settings.legacy_items = (uint8_t)legacy;
            p.reward[start] = (rando_reward){REWARD_PLANET, LEVEL_POKITARU};
            p.reward[heli] = (rando_reward){REWARD_ITEM, ITEM_HELI_PACK};
            if (route == 1) {
                p.reward[vendor] = (rando_reward){REWARD_ITEM, ITEM_THRUSTER_PACK};
            } else if (route == 2) {
                p.reward[bob] = legacy ? (rando_reward){REWARD_PLANET, LEVEL_HOVEN}
                    : (rando_reward){REWARD_SPECIAL, SPECIAL_RARITANIUM};
                if (!legacy) {
                    p.start_level = LEVEL_POKITARU;
                    p.reward[start] = (rando_reward){REWARD_PLANET, LEVEL_NOVALIS};
                }
            }
            for (int d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
                p.settings.difficulty = (uint8_t)d;
                if (route == 1) p.reward[bob] = (rando_reward){REWARD_NONE, 0};
                if (route == 2) p.reward[vendor] = (rando_reward){REWARD_NONE, 0};
                p.reward[novalis_vendor] = (rando_reward){REWARD_NONE, 0};
                rando_beatable(&p, spheres);
                CHECK((spheres[target] >= 0) == (route == 0));
                if (route == 1) p.reward[bob] = (rando_reward){REWARD_ITEM, ITEM_PILOTS_HELMET};
                if (route == 2) p.reward[vendor] = (rando_reward){REWARD_ITEM, ITEM_TRESPASSER};
                if (route == 2 && !legacy) {
                    rando_beatable(&p, spheres);
                    CHECK(spheres[target] == -1);
                    p.reward[novalis_vendor] = (rando_reward){REWARD_ITEM, ITEM_HYDRODISPLACER};
                }
                rando_beatable(&p, spheres);
                CHECK(spheres[target] >= 0);
            }
        }
    }
}

/* Random starting weapons: the start gives the drawn weapon, its place in the game the Bomb Glove;
 * Non-Broken never draws the R.Y.N.O.; gold weapons are drawn with or without the gold cases;
 * every seed is beatable and names its weapon in the spoiler log. */
static int same_reward(rando_reward a, rando_reward b) { return a.kind == b.kind && a.value == b.value; }
static void check_start_weapons(void) {
    static rando_plan p;
    static char text[1 << 16];
    int start = -1;
    for (size_t i = 0; i < rando_location_count; ++i)
        if (rando_locations[i].kind == LOC_START) start = (int)i;
    CHECK(start >= 0);
    const rando_reward glove = {REWARD_ITEM, ITEM_BOMB_GLOVE};
    for (int mode = RANDO_START_WEAPONS_NON_BROKEN; mode <= RANDO_START_WEAPONS_UNRESTRICTED; ++mode) {
        for (int gold = 0; gold <= 1; ++gold) {
            int golds = 0, rynos = 0, normals = 0;
            for (uint64_t seed = 1; seed <= 150; ++seed) {
                const rando_settings s = {seed * 0x9E3779B1ull & RANDO_SEED_MASK,
                    (uint8_t)(POOL_ALL | POOL_ITEMS | (gold ? POOL_GOLD_WEAPONS : 0)), 1,
                    DIFFICULTY_STANDARD, 0, (uint8_t)(seed % 4 == 0), (uint8_t)mode};
                CHECK(rando_solve(&s, &p) == 0);
                CHECK(rando_beatable(&p, NULL) && rando_stranded(&p) == 0);
                const rando_reward w = p.start_weapon;
                CHECK(w.kind == REWARD_ITEM || w.kind == REWARD_GOLD_WEAPON);
                /* A drawn Bomb Glove leaves the start as the game has it. */
                CHECK(same_reward(p.reward[start], w) && (p.shuffled[start] || same_reward(w, glove)));
                if (mode == RANDO_START_WEAPONS_NON_BROKEN) CHECK(w.value != ITEM_RYNO);
                golds += w.kind == REWARD_GOLD_WEAPON;
                rynos += w.value == ITEM_RYNO;
                normals += w.kind == REWARD_ITEM;
                /* The weapon is given once (by the start); a gold one's base weapon with it when
                 * the cases are not shuffled; the Bomb Glove once, unless the start's gold Bomb
                 * Glove gives it. */
                int weapon = 0, base = 0, gloves = 0;
                for (size_t i = 0; i < rando_location_count; ++i) {
                    weapon += same_reward(p.reward[i], w);
                    base += w.kind == REWARD_GOLD_WEAPON && same_reward(p.reward[i], (rando_reward){REWARD_ITEM, w.value});
                    gloves += same_reward(p.reward[i], glove);
                }
                CHECK(weapon == 1);
                if (!gold && w.kind == REWARD_GOLD_WEAPON) CHECK(base == 0);
                CHECK(gloves == (w.kind == REWARD_GOLD_WEAPON && w.value == ITEM_BOMB_GLOVE && !gold ? 0 : 1));
                const size_t size = rando_spoiler(&p, "1", text, sizeof text);
                CHECK(size > 0 && size < sizeof text);
                CHECK(strstr(text, mode == RANDO_START_WEAPONS_NON_BROKEN ? "Start gear  non-broken: "
                                                                          : "Start gear  unrestricted: ") != NULL);
            }
            printf("start weapons mode %d gold %d: %d normal, %d gold, %d R.Y.N.O.\n", mode, gold,
                   normals, golds, rynos);
            CHECK(golds > 0 && normals > 0);
            if (mode == RANDO_START_WEAPONS_UNRESTRICTED) CHECK(rynos > 0);
        }
    }
    /* A shuffled start draws no weapon, and a plain code's placement is untouched by the field. */
    const rando_settings shuffled = {0x1234ull, POOL_ALL, 0, DIFFICULTY_STANDARD, 0, 0,
                                     RANDO_START_WEAPONS_UNRESTRICTED};
    CHECK(rando_solve(&shuffled, &p) == 0 && p.start_weapon.kind == REWARD_NONE
          && p.settings.start_weapons == RANDO_START_WEAPONS_NONE);
}

/* Gold bolts: their own requirements; progression on them only with gold_progression, never on
 * the NOPROG ones but on expert; and none at all with it off, as before. */
static void check_gold_bolt_progression(void) {
    static rando_plan p;
    static char text[1 << 16];
    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_location* l = &rando_locations[i];
        if (l->kind != LOC_GOLD) continue;
        /* No gold bolt asks for the whole gadget set any more. */
        CHECK((l->hard & BIT(ITEM_SONIC_SUMMONER)) == 0 && (l->hard & BIT(ITEM_HOVERBOARD)) == 0);
        if (!strcmp(l->name, "Quartu: gold bolt 2"))
            CHECK(l->hard == (BIT(ITEM_SWINGSHOT) | SPECIAL_BIT(SPECIAL_CODEBOT)));
        if (!strcmp(l->name, "Novalis: gold bolt 3"))
            CHECK(l->hard == 0
                  && l->any == (BIT(ITEM_BOMB_GLOVE) | BIT(ITEM_DEVASTATOR) | BIT(ITEM_VISIBOMB)));
        if (!strcmp(l->name, "Drek's Fleet: gold bolt 2"))
            CHECK(l->soft == 0 && l->hard == (BIT(ITEM_PILOTS_HELMET) | BIT(ITEM_SWINGSHOT)
                  | BIT(ITEM_MAGNEBOOTS) | BIT(ITEM_HOLOGUISE)));
        if (!strcmp(l->name, "Hoven: gold bolt 2"))
            CHECK(l->hard == BIT(ITEM_HYDRODISPLACER) && l->soft == 0);
        const int marked = !strcmp(l->name, "Rilgar: gold bolt 2") || !strcmp(l->name, "Orxon: gold bolt 1")
                           || !strcmp(l->name, "Gemlik: gold bolt") || !strcmp(l->name, "Oltanis: gold bolt 1");
        CHECK(!!(l->flags & LOCF_NO_PROGRESSION) == marked);
    }
    for (size_t i = 0; i < rando_location_count; ++i)
        if (!strcmp(rando_locations[i].name, "Drek's Fleet: the CodeBot"))
            CHECK((rando_requirement(DIFFICULTY_STANDARD, i) & BIT(ITEM_HOLOGUISE)) == 0);
    for (int d = DIFFICULTY_RELAXED; d <= DIFFICULTY_EXPERT; ++d) {
        for (int on = 0; on <= 1; ++on) {
            int on_bolts = 0, on_marked = 0;
            for (uint64_t seed = 1; seed <= 120; ++seed) {
                rando_settings s = {seed * 0x9E3779B1ull & RANDO_SEED_MASK,
                    (uint8_t)(POOL_ALL | POOL_ITEMS | POOL_NPC_INFOBOTS), 1, (uint8_t)d};
                s.gold_progression = (uint8_t)on;
                CHECK(rando_solve(&s, &p) == 0);
                CHECK(rando_beatable(&p, NULL) && rando_stranded(&p) == 0);
                CHECK(p.settings.gold_progression == on);
                for (size_t i = 0; i < rando_location_count; ++i) {
                    const rando_location* l = &rando_locations[i];
                    const rando_reward r = p.reward[i];
                    const int prog = is_progression(r) || (r.kind == REWARD_SPECIAL
                        && (r.value == SPECIAL_RARITANIUM || r.value == SPECIAL_CODEBOT
                            || r.value == SPECIAL_ZOOMERATOR));
                    if (l->kind != LOC_GOLD || !prog) continue;
                    ++on_bolts;
                    on_marked += (l->flags & LOCF_NO_PROGRESSION) != 0;
                }
                const size_t size = rando_spoiler(&p, "1", text, sizeof text);
                CHECK(size > 0 && size < sizeof text);
                CHECK((strstr(text, "Gold bolts  may hold") != NULL) == on);
            }
            printf("gold bolt progression difficulty %d on %d: %d on gold bolts, %d on marked ones\n",
                   d, on, on_bolts, on_marked);
            CHECK(on ? on_bolts > 0 : on_bolts == 0);
            if (d != DIFFICULTY_EXPERT || !on) CHECK(on_marked == 0);
        }
    }
    /* With the gold bolts not shuffled the setting is dropped (no G: code for it). */
    rando_settings s = {0x55ull, (uint8_t)(POOL_ALL & ~POOL_GOLD), 1, DIFFICULTY_STANDARD};
    s.gold_progression = 1;
    CHECK(rando_solve(&s, &p) == 0 && p.settings.gold_progression == 0);
}

int main(int argc, char** argv) {
    const long n = argc > 1 ? atol(argv[1]) : 200;
    const long first = argc > 2 ? atol(argv[2]) : 0;
    check_tables();
    check_start_weapons();
    check_gold_bolt_progression();
    check_edwina_water_route();
    check_helga_without_heli_pack();
    check_eudora_warp_pad();
    check_rilgar_routes();
    check_blarg_hydrodisplacer_pickup();
    check_blarg_infobot_routes();
    check_batalia_routes();
    check_gaspar_helmet_route();
    check_pokitaru_routes();

    /* One fixed seed: its placement on every system. */
    static rando_plan p, q;
    const rando_settings fixed = {0x123456789Aull, POOL_ALL, 1, DIFFICULTY_STANDARD, 1};
    CHECK(rando_solve(&fixed, &p) == 0);
    printf(
        "fixed placement hash %016llx after %d attempt(s)\n",
        (unsigned long long)plan_hash(&p),
        p.attempts
    );
    CHECK(plan_hash(&p) == 0x772130839fdcf477ull);

    /* Every setting, n seeds each. */
    long solved = 0;
    int worst = 0;

    /* The legacy pools, each with and without the Items-menu pool (NPC coordinates and gold
     * cases have their own tests). */
    for (int set = 0; set < 2 * ((int)POOL_ALL + 1); ++set) {
        const int pools = (set & (int)POOL_ALL) | (set > (int)POOL_ALL ? (int)POOL_ITEMS : 0);
        for (int keep = 0; keep <= 1; ++keep) {
            for (int d = 0; d <= DIFFICULTY_EXPERT; ++d) {
                rando_rng r = {
                    (uint64_t)first * 0x9E3779B97F4A7C15ull + (uint64_t)(set * 6 + keep * 3 + d)
                };

                for (long k = 0; k < n; ++k) {
                    const rando_settings s = {
                        rando_next(&r) & RANDO_SEED_MASK, (uint8_t)pools, (uint8_t)keep, (uint8_t)d
                    };

                    if (rando_solve(&s, &p) != 0) {
                        char code[RANDO_CODE_SIZE];
                        rando_encode(&s, code);
                        fprintf(stderr, "no placement for %s\n", code);
                        exit(1);
                    }

                    check_plan(&s, &p);

                    if (k < 3) { /* the same seed, the same placement */
                        CHECK(
                            rando_solve(&s, &q) == 0
                            && memcmp(p.reward, q.reward, sizeof p.reward) == 0
                        );
                    }

                    worst = p.attempts > worst ? p.attempts : worst;
                    ++solved;
                }
            }
        }
    }
    /* A different seed, a different placement (almost always: here, for these two). */
    CHECK(rando_solve(&fixed, &p) == 0);
    const rando_settings other = {fixed.seed + 1, POOL_ALL, 1, DIFFICULTY_STANDARD, 1};
    CHECK(rando_solve(&other, &q) == 0 && memcmp(p.reward, q.reward, sizeof p.reward) != 0);

    /* The spoiler log names the code and ends beatable. */
    static char text[64 * 1024];
    const size_t need = rando_spoiler(&p, "test", text, sizeof text);
    CHECK(
        need <= sizeof text && strstr(text, "4ZRJ-6HB7-H6Q5") != NULL
        && strstr(text, "Beatable.") != NULL
    );
    CHECK(rando_spoiler(&p, "test", text, 16) == need && strlen(text) == 15);

    printf(
        "solver_test: ok, %ld placements beatable (seeds %ld..%ld of each setting), at most %d "
        "attempts\n",
        solved,
        first,
        first + n - 1,
        worst
    );
    return 0;
}
