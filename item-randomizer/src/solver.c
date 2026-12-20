/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The item randomizer's placement (rando.h): which reward each shuffled location gives.
 *
 * The fill is an assumed fill. The rewards that open the way somewhere (the progression items
 * and the planets' coordinates) are placed first, one at a time in a random order: for each, the
 * game is played through (a sweep) as if the player had every progression reward not yet placed,
 * and the reward goes to a random empty location that sweep reaches. Placing a reward only where
 * the game can be reached without it, with everything later still to come, keeps every seed
 * beatable; what is left (the other weapons and gadgets, the gold bolts) fills the rest at
 * random. The whole result is played through once more from the start, and a fill whose goal
 * cannot be reached (none of the tables' do: the tests try many) is tried again.
 *
 * A location is reached when its planet is unlocked, the player holds all it needs (`hard`), at
 * least one of its `any` and one of its `any2`, and its other `planets` are unlocked. A reward
 * that opens the way is never placed behind itself: every shuffled location can be had by the end
 * of a placement, or it is refused too.
 *
 * The difficulties all need the same (one logic level, Panda291's RAC1 world's). They differ in
 * where progression goes, as this randomizer has no bolts in its logic: expert puts it anywhere but
 * a gold bolt; standard keeps it out of costly purchases; relaxed out of the pricey ones too, and
 * puts each progression reward early: the earliest, in the game's own route, of three places drawn.
 *
 * Panda291's RAC1 options (rando.h) add to this, and a code without them places as before:
 *   - the packs, helmets and boots may stay out of the gadgets' shuffle;
 *   - the skill points are locations, each a gold bolt to the pool;
 *   - a purchase of 7,500 bolts or more needs the bolts (vendor_logic): the Metal Detector and
 *     somewhere to dig, or (all bolts) the planets open adding up to well over the price;
 *   - progressive rewards stand for the packs, the nanotech, or a weapon and its gold version: each
 *     gives the next of its set. A set is progressive only where every place of it is shuffled, as
 *     a place the game keeps gives its own item and a copy would be the next of the set;
 *   - with gold bolt packs, a gold bolt reward is that many gold bolts, and the gold bolts past
 *     what the cases need (Panda291's count) are bolt packs.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "rando.h"
#include "reward_pools.h"

/* ---- constants ---- */

/* A sweep's count of each progressive set had, by the reward's value. */
#define PROGRESSIVE_SETS RANDO_ITEM_COUNT

/* One requirement table per difficulty: DIFFICULTY_RELAXED, _STANDARD and _EXPERT. */
#define DIFFICULTY_COUNT 3

/* How many fills are tried before giving up; the tables never need more than a few thousand. */
#define MAX_ATTEMPTS 20000

/* Relaxed draws this many more places after the first and keeps the earliest of all of them. */
#define RELAXED_EXTRA_DRAWS 2

/* After this many fills, relaxed stops wanting each reward early: with few places shuffled, the
 * early ones run out before what must go late has been placed, and the seed needs the room. */
#define RELAXED_EARLY_ATTEMPTS 64

/* The generator's stream is the code's hash mixed with the seed shifted by this, so that two
 * settings with one seed (or two seeds with one setting) place differently. */
#define STREAM_SEED_SHIFT 13

/* ---- types and state ---- */

/* A playthrough's state: what the player holds and which locations it has had. */
typedef struct sweep {
    uint64_t items; /* BIT(item) of every item held */
    int gold;
    uint32_t planets;                 /* 1 << level of every planet unlocked */
    uint8_t had[RANDO_MAX_LOCATIONS]; /* 1 for each location reached */
    uint8_t sets[PROGRESSIVE_SETS];   /* progressive rewards had, by set */
} sweep;

/* What each location needs, by difficulty (rando_requirement), filled once by prepare. The solver
 * runs while the mod loads (and in the tests), one caller at a time, so these need no locking. */
static uint64_t s_need[DIFFICULTY_COUNT][RANDO_MAX_LOCATIONS];
static int s_need_ready;
static int s_legacy_items;
static int s_gold_progression; /* the plan's settings.gold_progression, for fits */
static const rando_plan* s_plan; /* the plan played, for its settings and progressive orders */
static uint64_t s_extra_progression; /* items the plan's options make progression */
static int32_t s_price[RANDO_MAX_LOCATIONS]; /* a purchase's bolts in the vendor logic, else 0 */

#include "starting_planet.h"

/* ---- the rules ---- */

/* Whether the reward opens the way somewhere: a planet, or one of the progression items. */
static int is_progression(rando_reward r) {
    const uint64_t items = rando_progression_items | s_extra_progression;
    if (r.kind == REWARD_PROGRESSIVE) {
        // The packs open the way; the nanotech does not; a weapon as its weapon does.
        return r.value == RANDO_PROGRESSIVE_PACKS
               || (r.value != RANDO_PROGRESSIVE_NANOTECH && (items & BIT(r.value)) != 0);
    }
    return (r.kind == REWARD_SPECIAL && (r.value == SPECIAL_RARITANIUM
                || r.value == SPECIAL_CODEBOT || r.value == SPECIAL_ZOOMERATOR))
           || r.kind == REWARD_PLANET
           || (r.kind == REWARD_ITEM && (items & BIT(r.value)) != 0);
}

/* ---- progressive rewards ---- */

int rando_progressive_size(rando_reward r) {
    if (r.kind != REWARD_PROGRESSIVE) return 0;
    return r.value == RANDO_PROGRESSIVE_PACKS ? 3 : 2;
}

rando_reward rando_progressive_step(const rando_plan* plan, rando_reward r, int count) {
    if (r.kind != REWARD_PROGRESSIVE) return r;
    if (count < 1 || count > rando_progressive_size(r)) return (rando_reward){REWARD_NONE, 0};
    if (r.value == RANDO_PROGRESSIVE_PACKS) {
        return (rando_reward){REWARD_ITEM, plan->pack_order[count - 1]};
    }
    if (r.value == RANDO_PROGRESSIVE_NANOTECH) {
        return (rando_reward){REWARD_SPECIAL, plan->nanotech_order[count - 1]};
    }
    return (rando_reward){count == 1 ? REWARD_ITEM : REWARD_GOLD_WEAPON, r.value};
}

/* The gadget rows a setting may keep out of the gadgets' shuffle, by what the game gives there. */
static unsigned gadget_group(const rando_location* l) {
    if (l->pool != POOL_GADGETS || l->vanilla.kind != REWARD_ITEM) return 0;
    switch (l->vanilla.value) {
        case ITEM_HELI_PACK:
        case ITEM_THRUSTER_PACK:
        case ITEM_HYDRO_PACK:
            return RANDO_KEEP_PACKS;
        case ITEM_SONIC_SUMMONER:
        case ITEM_PILOTS_HELMET:
        case ITEM_O2_MASK:
            return RANDO_KEEP_HELMETS;
        case ITEM_GRINDBOOTS:
        case ITEM_MAGNEBOOTS:
            return RANDO_KEEP_BOOTS;
        default:
            return 0;
    }
}

/* ---- the vendor logic (Panda291's world's can_buy) ---- */

/* What each purchase of 7,500 bolts or more costs, as Panda291's world prices it. */
static const struct {
    const char* name;
    int32_t price;
} k_prices[] = {
    {"Eudora: the vendor's Glove of Doom", 7500},
    {"Rilgar: the vendor's Mine Glove", 7500},
    {"Rilgar: the shady salesman", 150000},
    {"Batalia: the vendor's Devastator", 10000},
    {"Gaspar: the vendor's Walloper", 7500},
    {"Orxon: the vendor's Visibomb Gun", 15000},
    {"Orxon: Ultra Nanotech", 30000},
    {"Pokitaru: the vendor's Decoy Glove", 7500},
    {"Hoven: the vendor's Drone Device", 7500},
    {"Oltanis: the vendor's Tesla Claw", 40000},
    {"Gold weapon case: Tesla Claw", 60000},
    {"Gold weapon case: Bomb Glove", 20000},
    {"Gold weapon case: Devastator", 60000},
    {"Gold weapon case: Pyrocitor", 30000},
    {"Gold weapon case: Mine Glove", 10000},
    {"Gold weapon case: Blaster", 20000},
    {"Gold weapon case: Morph-o-Ray", 20000},
    {"Gold weapon case: Glove of Doom", 10000},
    {"Gold weapon case: Decoy Glove", 10000},
    {"Gold weapon case: Suck Cannon", 10000},
};

/* A price, rounded down to one of these, needs this many bolts in all (Panda291's lookup). */
static const int32_t k_bolts_needed[][2] = {
    {500, 500},     {1000, 1500},    {2000, 5500},    {2500, 16000},   {4000, 25000},
    {7500, 36500},  {10000, 75000},  {15000, 130000}, {20000, 150000}, {30000, 220000},
    {40000, 290000}, {60000, 350000}, {150000, 560000},
};

/* The bolts a planet is counted for once it is open (Panda291's; each once). */
static const int32_t k_planet_bolts[LEVEL_COUNT] = {
    [LEVEL_NOVALIS] = 4800, [LEVEL_KERWAN] = 2250, [LEVEL_EUDORA] = 4500, [LEVEL_BLARG] = 2250,
    [LEVEL_RILGAR] = 325,   [LEVEL_BATALIA] = 3000, [LEVEL_GASPAR] = 7850, [LEVEL_ORXON] = 4750,
    [LEVEL_POKITARU] = 2430, [LEVEL_HOVEN] = 2600, [LEVEL_OLTANIS] = 4150,
};

/* Whether the player has the Metal Detector and somewhere to dig with it (can_farm_bolts). */
static int dig_spots(const sweep* w) {
#define HAS(i) ((w->items & BIT(ITEM_##i)) != 0)
#define OPEN(l) ((w->planets & (1u << LEVEL_##l)) != 0)
    const int jump = HAS(HELI_PACK) || HAS(THRUSTER_PACK);
    const int long_range = HAS(VISIBOMB) || HAS(DEVASTATOR);
    const int medium = HAS(VISIBOMB) || HAS(RYNO) || HAS(DEVASTATOR) || HAS(BLASTER);
    return HAS(METAL_DETECTOR)
           && (OPEN(NOVALIS) || OPEN(KERWAN) || OPEN(ARIDIA) || OPEN(EUDORA) || OPEN(BATALIA)
               || OPEN(POKITARU) || OPEN(HOVEN) || OPEN(QUARTU)
               || (OPEN(RILGAR) && jump)
               || (OPEN(BLARG) && (HAS(SWINGSHOT) || (HAS(O2_MASK) && HAS(TRESPASSER))))
               || (OPEN(UMBRIS) && HAS(HELI_PACK) && HAS(SWINGSHOT))
               || (OPEN(GASPAR) && (jump || HAS(SWINGSHOT)))
               || (OPEN(ORXON) && HAS(O2_MASK))
               || (OPEN(GEMLIK) && HAS(MAGNEBOOTS) && HAS(SWINGSHOT) && HAS(TRESPASSER) && jump
                   && long_range)
               || (OPEN(OLTANIS) && (HAS(MAGNEBOOTS) || HAS(SWINGSHOT)))
               || (OPEN(KALEBO) && (medium || HAS(BOMB_GLOVE)) && (jump || HAS(SWINGSHOT)))
               || (OPEN(FLEET) && ((HAS(O2_MASK) && HAS(HYDRO_PACK)) || HAS(HOLOGUISE)))
               || (OPEN(VELDIN2) && HAS(MAGNEBOOTS) && HAS(THRUSTER_PACK) && HAS(TRESPASSER)
                   && HAS(HYDRODISPLACER) && HAS(SWINGSHOT)));
#undef HAS
#undef OPEN
}

/* Whether the player in w can pay for location i, as the vendor logic judges it. */
static int can_buy(const sweep* w, size_t i) {
    const int32_t price = s_price[i];
    const int logic = s_plan ? s_plan->settings.vendor_logic : RANDO_VENDOR_LOGIC_NONE;
    if (price < 7500 || logic == RANDO_VENDOR_LOGIC_NONE) return 1;
    if (dig_spots(w)) return 1;
    if (logic == RANDO_VENDOR_LOGIC_METAL_DETECTOR) return 0;
    int32_t needed = 0, total = 0;
    for (size_t k = 0; k < sizeof k_bolts_needed / sizeof k_bolts_needed[0]; ++k) {
        if (k_bolts_needed[k][0] <= price) needed = k_bolts_needed[k][1];
    }
    for (int level = 0; level < LEVEL_COUNT; ++level) {
        if (w->planets & (1u << level)) total += k_planet_bolts[level];
    }
    return total >= needed;
}

/* Whether the settings shuffle the location. */
int rando_location_shuffled(const rando_settings* s, const rando_location* l) {
    if (l->pool == POOL_ITEMS && s->legacy_items)
        return l->kind == LOC_GIVE && (s->pools & POOL_GADGETS) != 0;

    // Some places are never shuffled (an NPC's coordinates, the goal).
    if (l->kind == LOC_FIXED) {
        return (s->pools & POOL_NPC_INFOBOTS) && l->vanilla.kind == REWARD_PLANET
               && rando_npc_index(l->level, l->vanilla.value) >= 0;
    }

    // The starting Bomb Glove is the player's own when the starting gear is kept.
    if (l->kind == LOC_START && s->keep_start) {
        return 0;
    }

    // The skill points are locations only with their setting.
    if (l->kind == LOC_SKILL) {
        return s->skill_points && !s->rac2_code;
    }

    // The packs, helmets and boots may stay where the game has them.
    if (gadget_group(l) & s->keep_gadgets) {
        return 0;
    }

    return (s->pools & l->pool) != 0;
}

/* The items the location needs: the same at every difficulty (one logic level). */
uint64_t rando_requirement(int difficulty, size_t location) {
    (void)difficulty;
    return rando_locations[location].hard;
}

/* Fills the requirement tables the first time. */
static void prepare(void) {
    // Once is enough: the tables are fixed.
    if (!s_need_ready) {
        // Once is enough: the tables are fixed.
        for (int d = 0; d < DIFFICULTY_COUNT; ++d) {
            // One table per difficulty.
            for (size_t i = 0; i < rando_location_count; ++i) {
                s_need[d][i] = rando_requirement(d, i);
            }
        }

        // The purchases the vendor logic prices.
        for (size_t i = 0; i < rando_location_count; ++i) {
            s_price[i] = 0;
            for (size_t k = 0; k < sizeof k_prices / sizeof k_prices[0]; ++k) {
                if (strcmp(rando_locations[i].name, k_prices[k].name) == 0) s_price[i] = k_prices[k].price;
            }
        }

        s_need_ready = 1;
    }
}

/* Whether the player in w can have location i now: its planet is unlocked and it holds every item
 * the location needs at this difficulty. */
static int reachable(const sweep* w, int difficulty, size_t i) {
    const rando_location* l = &rando_locations[i];

    // A skill point is a place only with its setting.
    if (l->kind == LOC_SKILL && !(s_plan && s_plan->settings.skill_points)) {
        return 0;
    }

    uint64_t need=s_need[difficulty][i];
    uint32_t planets=l->planets;
    if (s_legacy_items) {
        if (l->kind==LOC_SPECIAL && l->key!=5) return 0;
        if (l->kind==LOC_SPECIAL && l->key==5) {
            need=BIT(ITEM_HELI_PACK) | BIT(ITEM_TRESPASSER); planets=1u<<LEVEL_HOVEN;
        }
        if (l->kind==LOC_GIVE && l->key==ITEM_SONIC_SUMMONER) need=BIT(ITEM_HOVERBOARD);
        need &= ~(SPECIAL_BIT(SPECIAL_ZOOMERATOR) | SPECIAL_BIT(SPECIAL_CODEBOT));
    }
    // Its planet and any other it takes, what it needs, and one of what it takes one of.
    return (l->kind != LOC_GOLD_CASE || w->gold >= 40) && (w->planets & (1u << l->level)) != 0
           && (planets & ~w->planets) == 0 && (need & ~w->items) == 0
           && (l->any == 0 || (l->any & w->items) != 0)
           && (l->any2 == 0 || (l->any2 & w->items) != 0) && can_buy(w, i);
}

/* Adds a reward to what the player in w holds (a gold bolt adds nothing that opens a way). */
static void take(sweep* w, rando_reward r) {
    // A progressive reward is the next of its set.
    if (r.kind == REWARD_PROGRESSIVE && s_plan) {
        const int count = r.value < PROGRESSIVE_SETS ? ++w->sets[r.value] : 0;
        r = rando_progressive_step(s_plan, r, count);
    }

    // A gold weapon is its weapon too, but with progressive_weapons vanilla.
    if (r.kind == REWARD_GOLD_WEAPON && s_plan
        && s_plan->settings.progressive_weapons == RANDO_PROGRESSIVE_WEAPONS_VANILLA) {
        return;
    }

    // An item goes into the item set, a planet into the planet set.
    if (r.kind == REWARD_ITEM || r.kind == REWARD_GOLD_WEAPON) {
        w->items |= BIT(r.value);
    } else if (r.kind == REWARD_SPECIAL) {
        w->items |= SPECIAL_BIT(r.value);
    } else if (r.kind == REWARD_PLANET) {
        w->planets |= 1u << r.value;
    } else if (r.kind == REWARD_GOLD_BOLT) {
        w->gold += rando_gold_count(r);
    }
}

/* ---- the sweep ---- */

/* Plays on from w until nothing more is reached: every location reached gives reward[i] (a
 * location with REWARD_NONE that is shuffled and empty gives nothing). */
static void play(sweep* w, int difficulty, const rando_reward* reward) {
    // Each round may reach places that open more, so go on until a round reaches nothing.
    for (int more = 1; more;) {
        more = 0;

        // One round: reach every location now reachable.
        for (size_t i = 0; i < rando_location_count; ++i) {
            // A place not had yet and reachable now is had, and gives its reward.
            if (!w->had[i] && reachable(w, difficulty, i)) {
                w->had[i] = 1;
                take(w, reward[i]);
                more = 1;
            }
        }
    }
}

/* The tutorial checks remain logically reachable; the selected first planet is unlocked too. */
static void start(sweep* w, const rando_plan* plan) {
    memset(w, 0, sizeof *w);
    w->planets = (1u << LEVEL_VELDIN) | (1u << plan->start_level);
    w->items = BIT(ITEM_WRENCH);
}

/* The index of the goal location (beating the game); 0 if the table has none. */
static size_t goal(void) {
    // The row marked as the goal.
    for (size_t i = 0; i < rando_location_count; ++i) {
        // The row marked as the goal.
        if (rando_locations[i].flags & LOCF_GOAL) {
            return i;
        }
    }

    return 0;
}

/* Whether a progression reward may go to location i at this difficulty: relaxed keeps them out of
 * costly and pricey purchases, standard out of costly purchases. A gold bolt takes one only with
 * gold_progression. */
static int fits(int difficulty, size_t i) {
    const rando_location* l = &rando_locations[i];

    // A gold case is the postgame shop: what the way on needs is never in one.
    if (l->kind == LOC_GOLD_CASE) {
        return 0;
    }

    // A gold bolt holds what the way on needs only when the settings let it.
    if (l->kind == LOC_GOLD && !s_gold_progression) {
        return 0;
    }

    // Expert puts progression anywhere else.
    if (difficulty == DIFFICULTY_EXPERT) {
        return 1;
    }

    // Standard and relaxed keep it out of purchases a player cannot afford early.
    if (l->flags & LOCF_COSTLY) {
        return 0;
    }

    return difficulty != DIFFICULTY_RELAXED || (l->flags & LOCF_PRICEY) == 0;
}

/* Shuffles the first n rewards of a in place (Fisher-Yates, one draw per step). */
static void shuffle(rando_rng* r, rando_reward* a, size_t n) {
    // From the end, swap each position with a random one at or before it.
    for (size_t i = n; i > 1; --i) {
        const size_t j = rando_below(r, (uint32_t)i);
        const rando_reward t = a[i - 1];
        a[i - 1] = a[j];
        a[j] = t;
    }
}

/* ---- the starting weapon ---- */

/* The weapons a random starting weapon is drawn from, as the Archipelago world's: the normal
 * weapons, then the gold ones (the gold cases' rewards, whether or not the cases are shuffled);
 * Non-Broken leaves out the R.Y.N.O. Returns how many are in out. */
static size_t start_weapon_choices(int mode, int gadgets_shuffled, rando_reward* out) {
    static const uint8_t k_weapons[] = {
        ITEM_SUCK_CANNON, ITEM_BOMB_GLOVE,   ITEM_DEVASTATOR,    ITEM_VISIBOMB,
        ITEM_TAUNTER,     ITEM_BLASTER,      ITEM_PYROCITOR,     ITEM_MINE_GLOVE,
        ITEM_WALLOPER,    ITEM_TESLA_CLAW,   ITEM_GLOVE_OF_DOOM, ITEM_MORPH_O_RAY,
        ITEM_RYNO,        ITEM_DRONE_DEVICE, ITEM_DECOY_GLOVE,
    };
    size_t n = 0;
    for (size_t i = 0; i < sizeof k_weapons; ++i) {
        if (mode == RANDO_START_WEAPONS_NON_BROKEN && k_weapons[i] == ITEM_RYNO) continue;
        if (mode == RANDO_START_WEAPONS_RANDOM_ITEM && k_weapons[i] == ITEM_DRONE_DEVICE) continue;
        out[n++] = (rando_reward){REWARD_ITEM, k_weapons[i]};
    }
    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_location* l = &rando_locations[i];
        if (l->kind != LOC_GOLD_CASE || l->vanilla.kind != REWARD_GOLD_WEAPON) continue;
        if (mode == RANDO_START_WEAPONS_NON_BROKEN && l->vanilla.value == ITEM_RYNO) continue;
        out[n++] = l->vanilla;
    }
    // Random Item: with the gadgets shuffled, Panda291's six starting gadgets too.
    if (mode == RANDO_START_WEAPONS_RANDOM_ITEM && (gadgets_shuffled)) {
        static const uint8_t k_gadgets[] = {ITEM_SWINGSHOT, ITEM_TRESPASSER, ITEM_HYDRODISPLACER,
                                            ITEM_METAL_DETECTOR, ITEM_PDA, ITEM_HOLOGUISE};
        for (size_t i = 0; i < sizeof k_gadgets; ++i) {
            out[n++] = (rando_reward){REWARD_ITEM, k_gadgets[i]};
        }
    }
    return n;
}

/* The reward a location gives in place of its own, once the start's weapon took the Bomb Glove's
 * place: the start gives the weapon, and the place that gives it in the game the Bomb Glove. A
 * gold weapon's place is its case when the cases are shuffled, else its base weapon's (receiving
 * a gold weapon gives the base weapon too). Returns 1 when that is not the location's own. */
static int start_weapon_swap(
    const rando_settings* s, const rando_plan* plan, const rando_location* l, rando_reward* r
) {
    const rando_reward w = plan->start_weapon;
    if (w.kind == REWARD_NONE) return 0;
    if (l->kind == LOC_START) {
        const int changed = r->kind != w.kind || r->value != w.value;
        *r = w;
        return changed;
    }
    rando_reward place = w;
    if (w.kind == REWARD_GOLD_WEAPON && !(s->pools & POOL_GOLD_WEAPONS)) place.kind = REWARD_ITEM;
    if (r->kind != place.kind || r->value != place.value
        || (place.kind == REWARD_ITEM && place.value == ITEM_BOMB_GLOVE)) {
        return 0;
    }
    *r = (rando_reward){REWARD_ITEM, ITEM_BOMB_GLOVE};
    return 1;
}

/* ---- the fill ---- */

/* The progressive set a reward belongs to, or -1: a pack, a nanotech, a weapon with a gold case
 * or its gold version. */
int rando_progressive_set(rando_reward r) {
    if (r.kind == REWARD_ITEM
        && (r.value == ITEM_HELI_PACK || r.value == ITEM_THRUSTER_PACK || r.value == ITEM_HYDRO_PACK)) {
        return RANDO_PROGRESSIVE_PACKS;
    }
    if (r.kind == REWARD_SPECIAL
        && (r.value == SPECIAL_PREMIUM_NANOTECH || r.value == SPECIAL_ULTRA_NANOTECH)) {
        return RANDO_PROGRESSIVE_NANOTECH;
    }
    if ((r.kind == REWARD_ITEM || r.kind == REWARD_GOLD_WEAPON) && r.value >= ITEM_SUCK_CANNON
        && r.value < PROGRESSIVE_SETS) {
        return r.value;
    }
    return -1;
}

/* One try at a placement: the assumed fill described at the top. 0 when every reward found a
 * place; -1 when a progression reward had nowhere to go (the caller tries again). */
static int fill(const rando_settings* s, rando_rng* rng, rando_plan* plan, int early) {
    rando_reward prog[RANDO_MAX_LOCATIONS], rest[RANDO_MAX_LOCATIONS];
    size_t np = 0, nr = 0;

    uint8_t swapped[RANDO_MAX_LOCATIONS];
    rando_reward original[RANDO_MAX_LOCATIONS];

    // Every location: whether it is shuffled, and the reward it holds in the game.
    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_location* l = &rando_locations[i];
        plan->shuffled[i] = (uint8_t)rando_location_shuffled(s, l);
        original[i] = l->vanilla;
        if (s->random_start && plan->start_level != LEVEL_NOVALIS
            && original[i].kind == REWARD_PLANET && original[i].value == plan->start_level)
            original[i].value = LEVEL_NOVALIS;
        swapped[i] = (uint8_t)start_weapon_swap(s, plan, l, &original[i]);
    }

    // The progressive sets: each only where every place of it is shuffled.
    uint8_t progressive[PROGRESSIVE_SETS] = {0};
    progressive[RANDO_PROGRESSIVE_PACKS] = s->progressive_packs != RANDO_PROGRESSIVE_ORDER_VANILLA;
    progressive[RANDO_PROGRESSIVE_NANOTECH] =
        s->progressive_nanotech != RANDO_PROGRESSIVE_ORDER_VANILLA;
    if (s->progressive_weapons == RANDO_PROGRESSIVE_WEAPONS_PROGRESSIVE) {
        for (size_t i = 0; i < rando_location_count; ++i) {
            if (rando_locations[i].kind == LOC_GOLD_CASE && original[i].kind == REWARD_GOLD_WEAPON
                && original[i].value < PROGRESSIVE_SETS) {
                progressive[original[i].value] = 1;
            }
        }
    }
    for (size_t i = 0; i < rando_location_count; ++i) {
        const int set = rando_progressive_set(original[i]);
        if (set >= 0 && !plan->shuffled[i]) progressive[set] = 0;
    }

    // Every location: pool its reward if it is shuffled.
    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_location* l = &rando_locations[i];
        const int weapon_swapped = swapped[i];
        rando_reward reward = original[i];
        plan->reward[i] = reward;
        if (s->random_start && l->level == LEVEL_VELDIN && l->kind == LOC_FIXED)
            plan->reward[i].value = (uint8_t)plan->start_level;
        if ((l->kind == LOC_GOLD_CASE || l->kind == LOC_SKILL) && !plan->shuffled[i]) {
            plan->reward[i].kind = REWARD_NONE;
        }

        // A shuffled location starts empty, and its vanilla reward joins the pool to hand out.
        if (plan->shuffled[i]) {
            plan->reward[i].kind = REWARD_NONE;
            plan->reward[i].value = 0;
            const int set = rando_progressive_set(reward);
            if (set >= 0 && progressive[set]) {
                reward = (rando_reward){REWARD_PROGRESSIVE, (uint8_t)set};
            }

            // Rewards that open the way are placed first; the rest fill what is left. A gold
            // case's copy of a progressive weapon opens nothing its first copy does not (the
            // Archipelago world's rule): it joins the rest, as the cases take no progression.
            if (is_progression(reward) && l->kind != LOC_GOLD_CASE) {
                prog[np++] = reward;
            } else {
                rest[nr++] = reward;
            }
        }
        // A fixed coordinate exchange still uses source collection state at runtime.
        if (!plan->shuffled[i] && reward.kind == REWARD_PLANET
            && reward.value != l->vanilla.value) plan->shuffled[i] = 1;
        // So does the start's weapon, and the Bomb Glove at its place: each gives the other.
        if (!plan->shuffled[i] && weapon_swapped) plan->shuffled[i] = 1;
    }

    // Gold bolt packs: enough gold bolt rewards for the cases and some more (Panda291's count, 1 +
    // 60 gold bolts' worth), each that many gold bolts; the others are bolt packs.
    if (s->gold_pack > 1) {
        int left = 1 + (60 + s->gold_pack - 1) / s->gold_pack;
        for (size_t k = 0; k < nr; ++k) {
            if (rest[k].kind == REWARD_GOLD_BOLT) {
                rest[k] = left-- > 0 ? (rando_reward){REWARD_GOLD_BOLT, s->gold_pack}
                                     : (rando_reward){REWARD_BOLTS, 0};
            }
        }
    }

    shuffle(rng, prog, np);
    shuffle(rng, rest, nr);
    const int d = s->difficulty;
    size_t candidates[RANDO_MAX_LOCATIONS];

    // One progression reward at a time, the last drawn first.
    while (np > 0) {
        const rando_reward r = prog[--np];
        sweep w;
        start(&w, plan);

        // Assume the player holds every progression reward not yet placed, so this one goes only
        // where the game can be reached without it.
        for (size_t k = 0; k < np; ++k) {
            take(&w, prog[k]); /* assumed: the rewards still to place */
        }

        play(&w, d, plan->reward);
        size_t nc = 0;

        // The places this reward may take: shuffled, empty, reached by the sweep, and allowed at
        // this difficulty.
        for (size_t i = 0; i < rando_location_count; ++i) {
            // Every location that can take this reward.
            if (plan->shuffled[i] && plan->reward[i].kind == REWARD_NONE && w.had[i]
                && fits(d, i)) {
                candidates[nc++] = i;
            }
        }

        // No place left to put it: this fill has failed.
        if (nc == 0) {
            return -1;
        }

        size_t at = candidates[rando_below(rng, (uint32_t)nc)];

        // Relaxed wants each progression reward early: the earliest in the game's route of three
        // places drawn.
        if (d == DIFFICULTY_RELAXED && early) {
            // Draw more places and keep the earliest.
            for (int k = 0; k < RELAXED_EXTRA_DRAWS; ++k) {
                const size_t other = candidates[rando_below(rng, (uint32_t)nc)];
                at = rando_locations[other].step < rando_locations[at].step ? other : at;
            }
        }

        plan->reward[at] = r;
    }

    // Cases cannot contain their own Gold Bolt currency. Fill them first from
    // non-currency filler; progression is already outside the postgame shop.
    if (s->pools & POOL_GOLD_WEAPONS) {
        for (size_t i = 0; i < rando_location_count; ++i) {
            if (rando_locations[i].kind != LOC_GOLD_CASE || !plan->shuffled[i]) {
                continue;
            }
            size_t choices[RANDO_MAX_LOCATIONS], count = 0;
            for (size_t j = 0; j < nr; ++j) {
                if (rest[j].kind != REWARD_GOLD_BOLT) {
                    choices[count++] = j;
                }
            }
            if (!count) {
                return -1;
            }
            size_t pick = choices[rando_below(rng, (uint32_t)count)];
            plan->reward[i] = rest[pick];
            memmove(rest + pick, rest + pick + 1, (nr - pick - 1) * sizeof rest[0]);
            --nr;
        }
    }
    size_t k = 0;

    // The other rewards go to the places still empty, in the order they were shuffled.
    for (size_t i = 0; i < rando_location_count; ++i) {
        // Every empty shuffled location takes the next of the other rewards.
        if (plan->shuffled[i] && plan->reward[i].kind == REWARD_NONE) {
            plan->reward[i] = rest[k++];
        }
    }

    return k == nr ? 0 : -1;
}

int rando_start_safe(const rando_plan* plan) {
    if (!plan->settings.random_start) return plan->start_level == LEVEL_VELDIN;
    const int level = plan->start_level, difficulty = plan->settings.difficulty;
    if (level <= LEVEL_VELDIN || level >= LEVEL_VELDIN2) return 0;
    if (start_route_open(level, difficulty, BIT(ITEM_WRENCH))) return 1;
    if (!start_ship_vendor(level)) return 0;
    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_location* l = &rando_locations[i];
        const rando_reward reward = plan->reward[i];
        if (l->kind == LOC_VENDOR && l->level == level && reward.kind == REWARD_ITEM
            && start_route_open(level, difficulty, BIT(ITEM_WRENCH) | BIT(reward.value))) return 1;
    }
    return 0;
}

/* The plan the rules below play: its settings, the items its options make progression, and its
 * progressive orders. */
static void use_plan(const rando_plan* plan) {
    s_plan = plan;
    s_gold_progression = plan->settings.gold_progression;
    s_extra_progression = 0;
    // The Metal Detector opens purchases with the vendor logic; the Morph-o-Ray a skill point.
    if (plan->settings.vendor_logic != RANDO_VENDOR_LOGIC_NONE) {
        s_extra_progression |= BIT(ITEM_METAL_DETECTOR);
    }
    if (plan->settings.skill_points) {
        s_extra_progression |= BIT(ITEM_MORPH_O_RAY);
    }
}

/* Puts a set in its order: as it is, reversed, or shuffled by the stream. */
static void order_set(uint8_t* set, size_t n, int order, rando_rng* rng) {
    if (order == RANDO_PROGRESSIVE_ORDER_REVERSED) {
        for (size_t i = 0; i < n / 2; ++i) {
            const uint8_t t = set[i];
            set[i] = set[n - 1 - i];
            set[n - 1 - i] = t;
        }
    } else if (order == RANDO_PROGRESSIVE_ORDER_RANDOM) {
        for (size_t i = n; i > 1; --i) {
            const size_t j = rando_below(rng, (uint32_t)i);
            const uint8_t t = set[i - 1];
            set[i - 1] = set[j];
            set[j] = t;
        }
    }
}

/* The orders the progressive packs and nanotech give their sets in (the Archipelago world's). */
static void plan_orders(rando_plan* plan, rando_rng* rng) {
    plan->pack_order[0] = ITEM_HELI_PACK;
    plan->pack_order[1] = ITEM_THRUSTER_PACK;
    plan->pack_order[2] = ITEM_HYDRO_PACK;
    plan->nanotech_order[0] = SPECIAL_PREMIUM_NANOTECH;
    plan->nanotech_order[1] = SPECIAL_ULTRA_NANOTECH;
    order_set(plan->pack_order, 3, plan->settings.progressive_packs, rng);
    order_set(plan->nanotech_order, 2, plan->settings.progressive_nanotech, rng);
}

/* Fills plan for the settings, trying again until a fill holds; 0, or -1 when none did. */
int rando_solve(const rando_settings* s, rando_plan* plan) {
    s_legacy_items=s->legacy_items;
    prepare();
    memset(plan, 0, sizeof *plan);
    plan->settings = *s;
    plan->settings.seed &= RANDO_SEED_MASK;
    plan->settings.pools &= POOL_EXTENDED_ALL;

    // A difficulty out of range is read as standard.
    if (plan->settings.difficulty > DIFFICULTY_EXPERT) {
        plan->settings.difficulty = DIFFICULTY_STANDARD;
    }

    // A starting weapon is only given at a start kept out of the shuffle, a progressive weapon
    // with the gold cases shuffled, a gold bolt pack with the gold bolts.
    rando_settings_normalize(&plan->settings);
    use_plan(plan);

    // Gold bolts hold progression only when they are shuffled.
    plan->settings.gold_progression =
        (uint8_t)(plan->settings.gold_progression && (plan->settings.pools & POOL_GOLD));
    s_gold_progression = plan->settings.gold_progression;

    // The stream: the code's payload, so that every setting changes the whole placement.
    char code[RANDO_CODE_SIZE];
    rando_encode(&plan->settings, code);
    rando_rng rng = {rando_seed_of_text(code) ^ (plan->settings.seed << STREAM_SEED_SHIFT)};

    // The progressive orders: the set's own, reversed, or drawn (other codes draw nothing here).
    plan_orders(plan, &rng);

    // The starting weapon, drawn once, before any planet or fill (other codes draw nothing here).
    if (plan->settings.start_weapons != RANDO_START_WEAPONS_NONE) {
        rando_reward choices[RANDO_MAX_LOCATIONS];
        const size_t n = start_weapon_choices(
            plan->settings.start_weapons, (plan->settings.pools & POOL_GADGETS) != 0, choices
        );
        plan->start_weapon = choices[rando_below(&rng, (uint32_t)n)];
    }

    int starts[LEVEL_COUNT], count = 0;
    if (s->random_start) {
        for (int level = 1; level < LEVEL_VELDIN2; ++level) {
            int allowed = start_route_open(level, plan->settings.difficulty, BIT(ITEM_WRENCH));
            if (start_ship_vendor(level)) {
                for (size_t i = 0; !allowed && i < rando_location_count; ++i) {
                    const rando_location* l = &rando_locations[i];
                    if (!rando_location_shuffled(s, l) || l->vanilla.kind != REWARD_ITEM) continue;
                    for (size_t j = 0; j < rando_location_count; ++j) {
                        if (rando_locations[j].level == level && rando_locations[j].kind == LOC_VENDOR
                            && rando_location_shuffled(s, &rando_locations[j]) && fits(s->difficulty, j)
                            && start_route_open(level, s->difficulty, BIT(ITEM_WRENCH) | BIT(l->vanilla.value)))
                            allowed = 1;
                    }
                }
            }
            if (allowed) starts[count++] = level;
        }
        if (!count) return -1;
    }

    // A new fill each attempt, from the stream's next numbers, until one holds.
    for (int attempt = 1; attempt <= MAX_ATTEMPTS; ++attempt) {
        plan->attempts = attempt;
        if (s->random_start) plan->start_level = starts[rando_below(&rng, (uint32_t)count)];

        // A fill that placed everything is played through once more from the start, to be sure.
        if (fill(&plan->settings, &rng, plan, attempt <= RELAXED_EARLY_ATTEMPTS) == 0
            && rando_start_safe(plan) && rando_beatable(plan, 0) && rando_stranded(plan) == 0) {
            return 0;
        }
    }

    return -1;
}

/* ---- the playthrough ---- */

/* Plays plan through from the start, sphere by sphere; 1 when the goal is reached. spheres, when
 * not null, gets each location's sphere (0 for the start, -1 for never). */
int rando_beatable(const rando_plan* plan, int* spheres) {
    s_legacy_items=plan->settings.legacy_items;
    prepare();
    use_plan(plan);
    const int d = plan->settings.difficulty;
    sweep w;
    start(&w, plan);

    // Locations never reached stay at -1.
    if (spheres) {
        // Each location's sphere, which is never until the playthrough reaches it.
        for (size_t i = 0; i < rando_location_count; ++i) {
            spheres[i] = -1;
        }
    }

    // Sphere by sphere: what is reachable with what was had before it.
    for (int sphere = 0;; ++sphere) {
        uint8_t now[RANDO_MAX_LOCATIONS];
        size_t found = 0;

        // Which locations this sphere reaches, from what the earlier spheres gave.
        for (size_t i = 0; i < rando_location_count; ++i) {
            now[i] = !w.had[i] && reachable(&w, d, i);
            found += now[i];
        }

        // Nothing new reached: the playthrough is over.
        if (found == 0) {
            break;
        }

        // This sphere's places are had together, after the sphere is found, so each needs only
        // what earlier spheres gave.
        for (size_t i = 0; i < rando_location_count; ++i) {
            // The sphere's locations are had together.
            if (now[i]) {
                w.had[i] = 1;
                take(&w, plan->reward[i]);

                // Note the sphere the location was had in.
                if (spheres) {
                    spheres[i] = sphere;
                }
            }
        }
    }

    return w.had[goal()];
}

/* How many shuffled locations the playthrough never reaches. */
int rando_stranded(const rando_plan* plan) {
    s_legacy_items=plan->settings.legacy_items;
    prepare();
    use_plan(plan);
    sweep w;
    start(&w, plan);
    play(&w, plan->settings.difficulty, plan->reward);
    int n = 0;

    // A shuffled location the whole game does not reach holds a reward nobody can have.
    for (size_t i = 0; i < rando_location_count; ++i) {
        n += plan->shuffled[i] && !w.had[i];
    }

    return n;
}

/* ---- the spoiler log ---- */

/* A bounded text buffer: used counts what was wanted, even past size. */
typedef struct out {
    char* p;
    size_t size, used;
} out;

#if defined(__GNUC__)
static void put(out* o, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
#endif

/* Appends printf-style text to o; what does not fit is counted but not stored. */
static void put(out* o, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char* at = o->used < o->size ? o->p + o->used : 0;
    const size_t room = o->used < o->size ? o->size - o->used : 0;
    const int n = vsnprintf(at, room, fmt, ap);
    va_end(ap);

    // A formatting error adds nothing.
    if (n > 0) {
        o->used += (size_t)n;
    }
}

/* The reward in words, into buf. */
void rando_reward_name(rando_reward r, char* buf, size_t n) {
    if (r.kind == REWARD_GOLD_WEAPON) {
        snprintf(buf, n, "Gold %s", rando_item_name(r.value));
        return;
    }
    // The reward's kind picks its wording.
    switch (r.kind) {
        case REWARD_SPECIAL:
            snprintf(buf, n, "%s", rando_special_name(r.value));
            break;
        case REWARD_ITEM:
            snprintf(buf, n, "%s", rando_item_name(r.value));
            break;
        case REWARD_PLANET:
            snprintf(buf, n, "the coordinates of %s", rando_planet_name(r.value));
            break;
        case REWARD_GOLD_BOLT:
            if (rando_gold_count(r) > 1) {
                snprintf(buf, n, "%d gold bolts", rando_gold_count(r));
            } else {
                snprintf(buf, n, "a gold bolt");
            }
            break;
        case REWARD_BOLTS:
            snprintf(buf, n, "a bolt pack");
            break;
        case REWARD_PROGRESSIVE:
            if (r.value == RANDO_PROGRESSIVE_PACKS) {
                snprintf(buf, n, "Progressive Pack");
            } else if (r.value == RANDO_PROGRESSIVE_NANOTECH) {
                snprintf(buf, n, "Progressive Nanotech");
            } else {
                snprintf(buf, n, "Progressive %s", rando_item_name(r.value));
            }
            break;
        default:
            snprintf(buf, n, "nothing");
    }
}

/* The log's title, the seed code, the difficulty and the pools. */
static void put_header(out* o, const rando_plan* plan, const char* mod_version) {
    const rando_settings* s = &plan->settings;
    char code[RANDO_CODE_SIZE];
    rando_encode(s, code);
    put(o, "Ratchet & Clank item randomizer %s: spoiler log\n\n", mod_version);
    put(o, "Seed code   %s\n", code);
    put(o, "Difficulty  %s\n", rando_difficulty_name(s->difficulty));
    put(o,
        "Shuffled    %s%s%s%s%s%s%s%s\n",
        (s->pools & POOL_WEAPONS) ? "weapons " : "",
        (s->pools & POOL_GADGETS) ? "gadgets " : "",
        (s->pools & POOL_GOLD) ? "gold-bolts " : "",
        (s->pools & POOL_PLANETS) ? "infobots " : "",
        (s->pools & POOL_VENDOR) ? "vendor " : "",
        (s->pools & POOL_NPC_INFOBOTS) ? "NPC-infobots " : "",
        (s->pools & POOL_GOLD_WEAPONS) ? "gold-cases " : "",
        (s->pools & POOL_ITEMS) ? "items " : "");
    if (s->gold_progression) put(o, "Gold bolts  may hold what the way on needs\n");
    if (s->keep_gadgets) {
        put(o, "Kept        %s%s%s\n", (s->keep_gadgets & RANDO_KEEP_PACKS) ? "packs " : "",
            (s->keep_gadgets & RANDO_KEEP_HELMETS) ? "helmets " : "",
            (s->keep_gadgets & RANDO_KEEP_BOOTS) ? "boots " : "");
    }
    if (s->skill_points) put(o, "Skill points are locations\n");
    if (s->vendor_logic) {
        put(o, "Vendor logic %s\n",
            s->vendor_logic == RANDO_VENDOR_LOGIC_ALL_BOLTS ? "all bolts" : "only the Metal Detector");
    }
    if (s->progressive_weapons) {
        put(o, "Weapons     %s\n",
            s->progressive_weapons == RANDO_PROGRESSIVE_WEAPONS_VANILLA ? "a gold weapon is only its upgrade"
                                                                        : "progressive");
    }
    if (s->progressive_packs) {
        char a[32], b[32], c[32];
        rando_reward_name((rando_reward){REWARD_ITEM, plan->pack_order[0]}, a, sizeof a);
        rando_reward_name((rando_reward){REWARD_ITEM, plan->pack_order[1]}, b, sizeof b);
        rando_reward_name((rando_reward){REWARD_ITEM, plan->pack_order[2]}, c, sizeof c);
        put(o, "Progressive packs    %s, %s, %s\n", a, b, c);
    }
    if (s->progressive_nanotech) {
        put(o, "Progressive nanotech %s, %s\n", rando_special_name(plan->nanotech_order[0]),
            rando_special_name(plan->nanotech_order[1]));
    }
    if (s->gold_pack > 1) put(o, "Gold bolts  %d to a reward\n", s->gold_pack);
    if (s->random_start) put(o, "Start planet %s\n", rando_planet_name(plan->start_level));
    if (plan->start_weapon.kind != REWARD_NONE) {
        char weapon[64];
        rando_reward_name(plan->start_weapon, weapon, sizeof weapon);
        put(o, "Start gear  %s: %s\n\n",
            s->start_weapons == RANDO_START_WEAPONS_NON_BROKEN    ? "non-broken"
            : s->start_weapons == RANDO_START_WEAPONS_RANDOM_ITEM ? "random item"
                                                                   : "unrestricted",
            weapon);
    } else {
        put(o, "Start gear  %s\n\n", s->keep_start ? "kept" : "shuffled");
    }
}

/* Every shuffled location's reward, grouped by planet; * marks a reward that opens the way. */
static void put_locations(out* o, const rando_plan* plan) {
    put(o, "Where everything is (* marks a reward that opens the way)\n");
    int level = -1;

    // Every shuffled location, grouped by planet.
    for (size_t i = 0; i < rando_location_count; ++i) {
        const rando_location* l = &rando_locations[i];

        // Locations that keep the game's own reward are not listed.
        if (!plan->shuffled[i]) {
            continue;
        }

        // A new planet gets its own heading; the skill points, last in the table, theirs.
        if (l->kind == LOC_SKILL && level != -2) {
            level = -2;
            put(o, "\nSkill points\n");
        } else if (l->kind != LOC_SKILL && l->level != level) {
            level = l->level;
            put(o, "\n%s\n", rando_planet_name(level));
        }

        char r[64];
        rando_reward_name(plan->reward[i], r, sizeof r);
        put(o, "  %-52s %s%s\n", l->name, is_progression(plan->reward[i]) ? "* " : "  ", r);
    }
}

/* The playthrough: for each sphere, the progression rewards and the goal reached in it. */
static void put_playthrough(out* o, const rando_plan* plan, const int* spheres) {
    put(o, "\nA playthrough (each sphere needs only what the spheres before it give)\n");

    // One heading and its lines for each sphere that has any.
    for (int sphere = 0; sphere < RANDO_MAX_LOCATIONS; ++sphere) {
        int any = 0;

        // The sphere's locations that matter to the route.
        for (size_t i = 0; i < rando_location_count; ++i) {
            // Only this sphere's places, and of those only the ones that matter to the route.
            if (spheres[i] != sphere
                || !(is_progression(plan->reward[i]) || (rando_locations[i].flags & LOCF_GOAL))) {
                continue;
            }

            // The sphere's heading comes with its first line.
            if (!any) {
                put(o, "\nSphere %d\n", sphere + 1);
                any = 1;
            }

            char r[64];
            rando_reward_name(plan->reward[i], r, sizeof r);
            put(o,
                "  %-52s %s\n",
                rando_locations[i].name,
                (rando_locations[i].flags & LOCF_GOAL) ? "the end" : r);
        }
    }
}

/* Writes the spoiler log into text (at most size bytes, terminated); returns the length it needed
 * with the terminator, which is more than size when the text was cut. */
size_t rando_spoiler(const rando_plan* plan, const char* mod_version, char* text, size_t size) {
    out o = {text, size, 0};

    // An empty log is a valid one if nothing else fits.
    if (size > 0) {
        text[0] = 0;
    }

    put_header(&o, plan, mod_version);

    int spheres[RANDO_MAX_LOCATIONS];
    const int ok = rando_beatable(plan, spheres);
    put_locations(&o, plan);
    put_playthrough(&o, plan, spheres);
    put(&o, "\n%s\n", ok ? "Beatable." : "NOT BEATABLE: please report this seed code.");
    return o.used + 1;
}
