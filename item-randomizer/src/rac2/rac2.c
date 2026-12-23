/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: the item randomizer in play (README.md, Going Commando). At load it reads the
 * settings, makes the seed's placement (solver2.c) and writes the spoiler log; in play it gives each
 * place's reward in place of the game's. The three discs (NTSC-U v1.01, PAL, USA v2.00) alike:
 * the port gives each disc's givers the same hook points, and discs2.h has where each keeps the
 * globals below.
 *
 * How the game is changed, only where a place is shuffled:
 *
 *   - Item_Give (GiveInventoryItem): the game gives item X at X's own place (an NPC, a pickup, an
 *     arena prize, a vendor's slot). The mod marks that place had and gives its reward instead,
 *     through the game's own GiveInventoryItem (owned, new, ammo, the vendor's list, the quick
 *     select). A place had already gives nothing again. Its reward is said in a line over the game
 *     (play_notice); the game's own words name X.
 *   - Item_Equip (EquipItem): most givers put X in the hero's hand right after they give it. Where
 *     the mod gave another item in X's place, the mod hands the giver's equip the reward instead,
 *     or drops it when the reward is not the player's to hold.
 *   - The givers that test X's owned byte before they give it, and the two level starts that place
 *     the hero by it: while their update runs, the mod shows them X's place's had state in place of
 *     the owned byte, and puts the player's own back after.
 *   - Endako sets the Grindboots and Clank's three packs itself (no GiveInventoryItem): each tick on
 *     Endako an owned byte of those four that the player does not hold is that place had now.
 *   - Platinum bolts (Shuffle platinum bolts): the game keeps a byte per bolt picked up. A byte that
 *     turns on is that place had now: its reward is given. The count of platinum bolts the game
 *     reads (rac2.collectibles.platinum_count: Slim Cognito's mods, the pause screen) is the
 *     platinum bolts the player has had as rewards.
 *   - The vendors (Randomize Megacorp/Gadgetron Vendor, rac2_vendor.inc): the list shows each slot
 *     the game would sell and has not been bought, with its reward's model; buying it gives the
 *     reward. Up and Down switch the list between the weapons and ammunition.
 *   - The extra spaceship challenges: a challenge's win (the game's own count) is that place had.
 *   - Nanotech Boosts and Hypnomatic Parts (APRac2's, in every seed): the game keeps a byte per
 *     boost picked up; one that turns on is that place had now. While the hero's collection
 *     progress is worked out (rac2.hero.update_collection_progress) the game sees as many boosts
 *     as the player has had as rewards. The part bytes are the parts had as rewards (the gadgets
 *     menu's count, the Hypnotist's), but on a part's level while its place is not had, where its
 *     byte is off and turning on is that place had (a bit of the mod save data); a part's pickup
 *     is shown no Hypnomatic, so a Hypnomatic had does not hide it.
 *   - The game's "You got the X!" (an item, a part, a platinum bolt, a boost got): the reward of
 *     the place it was got at.
 *   - The OmniWrench upgrades' sellers (Tabora's, Aranos Prison's): while their update runs the
 *     wrench's record shows the level each sells from, or the one it sells once its place is had;
 *     a sale is that place had. An upgrade had raises the wrench a level (10000, then 12000).
 *   - Starting weapons: a new game gets the seed's two weapons at its first tick (they are not
 *     places, as in APRac2); the tutorial's Lancer and Gravity Bomb are not the player's unless
 *     they are those two, and they go where those two would have been in the pool.
 *   - Start at the Ship Shack (start_at_ship_shack, and always with Shuffle coordinates): a game
 *     on Aranos is flown to the Ship Shack, with the tutorial's weapons and the seed's starting
 *     coordinates on the ship's map (Oozla's, without Shuffle coordinates); one that leaves Aranos
 *     anyway is sent there from the next level.
 *   - Coordinates (Shuffle coordinates, rac2.planet.unlock): where the game puts a planet on the
 *     ship's map (a giver, a scene, a challenge), that place is had and its reward given instead. A
 *     level's load puts its own planet there too: that passes only for a planet the player has the
 *     coordinates of (and the Ship Shack).
 *   - Each level's start: every place had holds its reward (a save from before a reward, a death):
 *     what is missing is given again. Not in Aranos Prison, whose cell takes the packs away.
 *
 * The game tweaks (rac2_tweaks.inc) are ArchipelagoRAC2's options, on a game of this seed.
 *
 * In a party the host's seed counts, as in Ratchet & Clank: this game publishes its seed's code
 * (which carries its settings), and a member's game plays the host's placement until the party
 * goes, then its own again.
 *
 * What the game keeps: which NPC, pickup and wrench seller places are had, and whether the
 * starting weapons were given (the last bit), in its progress flags (chunk 5 of the save,
 * 0x1395B8 on NTSC-U v1.01), in bytes no code of any of the three discs reads (+0xC0..+0xC7: the
 * seed's tag, then a bit per place), so a save carries its own progress and a new game starts
 * with none. The vendors' slots bought are in OpenRAC's mod save data, with the seed's tag
 * (interface 1.16), and so are the coordinates' places had. Platinum bolts, challenges, Nanotech
 * Boosts and Hypnomatic Parts are the game's own records.
 *
 * New games only (the setting new_game_only, on by default): the mod changes a game only when its
 * progress carries this seed's tag. A new game gets the tag at its first tick in a level: it is on
 * Aranos (the tutorial), or its clock is the disc's zero.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "../reward_models/reward_models.h"
#include "boldan.h"
#include "config.h"
#include "discs2.h"
#include "gold_save_api.h"
#include "mod.h"
#include "openrac/openrac_mod.h"
#include "paths.h"
#include "play_query_api.h"
#include "rando2.h"
#include "ship_shortcut.h"
static int s_reward_models;
static int reward_model_resolve(void*, int, int, int);
static uint32_t reward_model_address(void*, uint32_t);

static const r2_disc* s_disc;

#define OWNED (s_disc->owned)
#define NEW_FLAG (s_disc->new_flag)
/* The quick select: i32[8] after the weapon in hand (ArchipelagoRAC2's quickselect, 0x1A73B8). */
#define QUICK (s_disc->equipped + 0x20u)
#define QUICK_SLOTS 8u
#define PROGRESS (s_disc->progress)
#define MARK_TAG (PROGRESS + 0xC0u)  /* the seed's tag, u32 */
#define MARK_BITS (PROGRESS + 0xC4u) /* a bit per NPC, pickup or wrench place, u32 */
#define MARK_START 31u               /* MARK_BITS: the starting weapons given */
/* The vendors', coordinates' and parts' places had (the slot bits, R2V3's), u32[2]: in the game's
 * own save too, as the tag is. OpenRAC keeps the mod save data beside each save, but Going
 * Commando's play host does not say which save the game plays, so a loaded save's data is never
 * taken: these places were forgotten at each load. The game's code reads its story bytes only below
 * +0xA8 (each load and store of the executable's and the levels' with this block's base). */
#define SLOT_BITS (PROGRESS + 0xB8u)
#define WRENCH_RECORD 10u /* the OmniWrench's byte in the weapons' records */

#define DIR_SIZE 512
#define PATH_SIZE 640
#define NOTICE_SIZE 160
#define SPOILER_SIZE 24576
#define PLATINUM_MAX 40

/* ---- state ---- */

static const openrac_api* s_api;
static openrac_mod* s_mod;
static r2_plan s_plan;
static char s_code[RANDO_CODE_SIZE];
static int s_location_of[R2_ITEM_COUNT]; /* the live place whose key is this item, -1 none */
static int s_mark_bit[R2_MAX_LOCATIONS]; /* the place's bit at MARK_BITS, -1 none */
static int
    s_slot_bit[R2_MAX_LOCATIONS]; /* a vendor slot's or coordinates' bit in the mod save data */
static int s_coord_of[32];        /* the live place that gives this planet's coordinates */
static int s_wrench_of[R2_WRENCH_COUNT]; /* the live place of each wrench seller, -1 none */
static void (*s_unlock)(int32_t level);
static uint8_t
    s_known[R2_MAX_LOCATIONS];       /* a platinum bolt's or challenge's had state, last seen */
static int s_got_last[2] = {-1, -1}; /* the platinum bolt's and the boost's place last had */
static int s_part_of[R2_PART_COUNT]; /* the live place of each Hypnomatic Part, -1 none */
static uint32_t s_known_loads = 0xFFFFFFFFu;
static rando_settings s_own_settings;
static int s_following;
static void (*s_give)(int32_t id);
static int32_t (*s_equip)(int32_t id);
static int32_t (*s_platinum)(void);
static int s_giving;
static uint32_t s_loads = 0xFFFFFFFFu;
static int s_new_game_only;
static uint32_t s_own_tag;
/* A blank Seed setting: each new game rolls its own seed with these settings, and a save of one
 * rolled before (seeds-rac2.txt keeps their codes) plays its own again when it is loaded. */
static int s_seed_blank;
#define SEED_HISTORY_MAX 64
static char s_seed_history[SEED_HISTORY_MAX][RANDO_CODE_SIZE];
static int s_seed_history_count;
static int play_settings(const rando_settings* settings);
static uint64_t fresh_seed(void);
static void write_files(int source);
static void slots_read(void* user);
static void seed_history_add(const char* code);
static uint32_t s_told_tag;
static int s_told = -1;
static int s_level = -1;

typedef struct standin {
    int item;
    uint8_t real;
} standin;

#define MAX_STANDINS 8
static standin s_standins[MAX_STANDINS];
static int s_standin_count;

/* ---- memory ---- */

static uint8_t* byte_at(uint32_t address) {
    return (uint8_t*)OPENRAC_G(s_api, s_api->relocate_data(address));
}

/* A place `offset` bytes into the global at `base`. OpenRAC moves some globals with each level (the
 * weapon table, the vendor's state) and pairs an address with the level's only within 0x100 bytes of
 * a global it knows; a place further in is moved as the globals around it are, a guess. So the global
 * is relocated, then the offset added. */
static uint8_t* field_at(uint32_t base, int32_t offset) {
    return (uint8_t*)OPENRAC_G(s_api, s_api->relocate_data(base) + (uint32_t)offset);
}

static uint32_t field32(uint32_t base, int32_t offset) {
    uint32_t v;
    memcpy(&v, field_at(base, offset), 4);
    return v;
}

static void set_field32(uint32_t base, int32_t offset, uint32_t v) {
    memcpy(field_at(base, offset), &v, 4);
}

static uint32_t get32(uint32_t address) {
    uint32_t v;
    memcpy(&v, byte_at(address), 4);
    return v;
}

static void set32(uint32_t address, uint32_t v) {
    memcpy(byte_at(address), &v, 4);
}

static uint8_t* owned(int item) {
    return byte_at(OWNED + (uint32_t)item);
}

static void log_line(int level, const char* text) {
    s_api->log(s_mod, level, text);
}

static uint32_t seed_tag(void) {
    return rando_seed_tag(s_code);
}

/* ---- new games only ---- */

enum {
    GATE_OURS,
    GATE_NEW,
    GATE_UNTAGGED,
    GATE_OTHER,
    GATE_TAKEN
};

static int tag_ours(uint32_t tag) {
    return tag != 0 && (tag == s_own_tag || tag == seed_tag());
}

static int rando_on(void) {
    return !s_new_game_only || tag_ours(get32(MARK_TAG));
}

static int never_saved(void) {
    const uint8_t* c = byte_at(s_disc->clock);

    for (int i = 0; i < 8; ++i) {
        if (c[i] != 0) {
            return 0;
        }
    }

    return 1;
}

/* New Game ran (rac2.save.new_game, the game's Save_NewGame). */
static void (*s_new_game)(void);

static void new_game_hook(void) {
    s_new_game();

    // A blank Seed setting: a new game rolls its own seed, with the same settings (so the same hook
    // points). Load Game runs this too, before it unpacks the save: a loaded save takes its own
    // seed back at its first tick (gate_tick, by its tag).
    if (s_seed_blank && !s_following) {
        rando_settings next = s_own_settings;
        next.seed = fresh_seed() & RANDO_SEED_MASK;

        if (play_settings(&next)) {
            s_own_settings = s_plan.settings;
            s_own_tag = seed_tag();
        } else {
            play_settings(&s_own_settings);
        }
    }
}

/* A new game: its clock is still the disc's zero, or it is on Aranos (the tutorial). The clock
 * alone is not enough: a game can start with the buffer the clock is read into already stamped.
 * New Game is not either: Load Game runs Save_NewGame too, before it unpacks the save. Aranos is:
 * its tutorial has no save, so a game there is a new one, or New Game's own save (the game writes
 * it as the tutorial starts, before the tag; the tutorial skipped, it is the only save there is).
 * Not the port's save_slot_current: Going Commando's play host had none (-1 for a save too). */
static int new_unsaved(void) {
    return never_saved() || s_level == R2_ARANOS;
}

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
                line,
                sizeof line,
                "item randomizer: a new game, randomized with seed %s from "
                "the start",
                s_code
            );
            break;
        case GATE_UNTAGGED:
            snprintf(
                line,
                sizeof line,
                "item randomizer: this game was not started with the item "
                "randomizer (its save has no seed tag), so it plays as the game does; start a "
                "new game to play seed %s",
                s_code
            );
            break;
        case GATE_OTHER:
            snprintf(
                line,
                sizeof line,
                "item randomizer: this game was started with another seed "
                "(tag %08X), not %s, so it plays as the game does; put that seed's code in the "
                "settings to go on with it",
                (unsigned)tag,
                s_code
            );
            break;
        case GATE_TAKEN:
            snprintf(
                line,
                sizeof line,
                "item randomizer: \"New games only\" is off: this game, "
                "started without seed %s, is randomized from here on",
                s_code
            );
            break;
        default:
            snprintf(line, sizeof line, "item randomizer: a game of seed %s, randomized", s_code);
            break;
    }

    log_line(
        what == GATE_UNTAGGED || what == GATE_OTHER ? OPENRAC_LOG_WARN : OPENRAC_LOG_INFO, line
    );
}

static void gate_tick(void) {
    const uint32_t tag = get32(MARK_TAG);

    if (tag == 0) {
        const int fresh = new_unsaved();

        if (fresh || !s_new_game_only) {
            set32(MARK_TAG, seed_tag());
            gate_tell(fresh ? GATE_NEW : GATE_TAKEN, seed_tag());

            if (s_seed_blank) {
                // This game's seed: remembered for the next start, kept for its saves, spoiler written.
                seed_history_add(s_code);
                write_files(SEED_FROM_NEW);
            }

            return;
        }
    }

    // A save of a seed rolled before (a blank Seed setting): that seed again, its slots with it,
    // when its settings take no hook point this start has not taken.
    if (tag != 0 && !tag_ours(tag) && s_seed_blank && !s_following) {
        for (int k = 0; k < s_seed_history_count; ++k) {
            rando_settings old;

            if (rando_seed_tag(s_seed_history[k]) != tag || !rando_decode(s_seed_history[k], &old)
                || !old.rac2_code) {
                continue;
            }

            const unsigned needs = R2O_PLATINUM | R2O_MEGACORP | R2O_GADGETRON | R2O_COORDS;

            if ((old.rac2 & ~s_own_settings.rac2) & needs) {
                char line[200];
                snprintf(
                    line,
                    sizeof line,
                    "item randomizer: this save is of seed %s, which shuffles "
                    "what this start's settings do not: turn on the same settings to go on with it",
                    s_seed_history[k]
                );
                log_line(OPENRAC_LOG_WARN, line);
                break;
            }

            if (play_settings(&old)) {
                s_own_settings = s_plan.settings;
                s_own_tag = seed_tag();
                slots_read(NULL);
                write_files(SEED_FROM_NEW); /* remembered: the next start goes on with it */
            } else {
                play_settings(&s_own_settings);
            }

            break;
        }
    }

    if (tag_ours(tag)) {
        if (s_told_tag != tag) {
            gate_tell(GATE_OURS, tag);
        }
    } else if (s_new_game_only) {
        gate_tell(tag == 0 ? GATE_UNTAGGED : GATE_OTHER, tag);
    }
}

/* ---- the vendors' slots bought, in the mod save data ---- */

#define SLOT_MAGIC 0x52325632u  /* "R2V2" */
#define SLOT_MAGIC3 0x52325633u /* "R2V3": the Hypnomatic Parts' places had are bits here too */
static uint64_t s_slots;
static uint32_t s_slots_loads = 0xFFFFFFFFu;
static int s_slots_parts; /* the data read is R2V3's */

/* The order the shuffled places were had in (the Item Log's, newest first), kept after the slots'
 * words: "R2LO", a count, then each place's index. A place had before it was kept is not in it. */
#define ORDER_MAGIC 0x52324C4Fu /* "R2LO" */
#define ORDER_MAX 512
static uint16_t s_order[ORDER_MAX];
static uint32_t s_order_count;
static uint8_t s_order_seen[ORDER_MAX]; /* had at the last look */
static int s_order_fresh = 1;           /* a game loaded or started: what it has is not new */
static uint32_t s_order_loads = 0xFFFFFFFFu;
static uint8_t s_save_bytes[16u + 8u + 2u * ORDER_MAX];

static void order_from(const uint8_t* bytes, uint32_t size) {
    uint32_t head[2];

    if (size < 24u) {
        return;
    }

    memcpy(head, bytes + 16, sizeof head);

    if (head[0] != ORDER_MAGIC || head[1] > ORDER_MAX || size < 24u + 2u * head[1]) {
        return;
    }

    for (uint32_t i = 0; i < head[1]; ++i) {
        uint16_t at;
        memcpy(&at, bytes + 24u + 2u * i, sizeof at);

        if (at < r2_location_count && at < ORDER_MAX) {
            s_order[s_order_count++] = at;
        }
    }
}

static uint64_t parts_from_bytes(void);

/* The slot bits in the game's save, the game the seed's (0 else). */
static uint64_t slots_kept(void) {
    if (!tag_ours(get32(MARK_TAG))) {
        return 0;
    }

    return (uint64_t)get32(SLOT_BITS) | ((uint64_t)get32(SLOT_BITS + 4u) << 32);
}

static void slots_read(void* user) {
    (void)user;
    const reward_save_api* api = reward_save_host(s_api);
    uint32_t state[4] = {0};
    s_slots = 0;
    s_slots_parts = 0;
    s_order_count = 0;
    const uint32_t size = api ? api->save_data_get(s_mod, s_save_bytes, sizeof s_save_bytes) : 0;

    if (size >= sizeof state && size <= sizeof s_save_bytes) {
        memcpy(state, s_save_bytes, sizeof state);
    }

    if ((state[0] == SLOT_MAGIC || state[0] == SLOT_MAGIC3) && state[1] == seed_tag()) {
        s_slots = (uint64_t)state[2] | ((uint64_t)state[3] << 32);
        s_slots_parts = state[0] == SLOT_MAGIC3;
        order_from(s_save_bytes, size);
    }

    // The game's own save's bits, where it has them: the data the host holds may be another save's
    // of the same seed (one played before in this start).
    const uint64_t kept = slots_kept();

    if (kept != 0) {
        s_slots = kept;
        s_slots_parts = 1; /* written with the parts' places, R2V3's */
    } else if (s_slots != 0 && tag_ours(get32(MARK_TAG))) {
        set32(SLOT_BITS, (uint32_t)s_slots); /* the host's (this start's) into the save */
        set32(SLOT_BITS + 4u, (uint32_t)(s_slots >> 32));
    }
}

/* The host installs a loaded save's data before game updates: read it again at each load. */
static uint64_t slots(void) {
    openrac_play_status st;
    memset(&st, 0, sizeof st);
    st.size = sizeof st;

    if (s_api->play_status(&st) == OPENRAC_HOOK_OK && st.loads != s_slots_loads) {
        s_slots_loads = st.loads;
        slots_read(NULL);
    }

    return s_slots;
}

/* Writes R2V3: data from before it (R2V2, or none) gets the parts' places from the game's part
 * bytes first, which were those places had then. */
static void slots_write(uint64_t bits) {
    const reward_save_api* api = reward_save_host(s_api);

    if (!s_slots_parts) {
        bits |= parts_from_bytes();
        s_slots_parts = 1;
    }

    const uint32_t state[4] = {SLOT_MAGIC3, seed_tag(), (uint32_t)bits, (uint32_t)(bits >> 32)};
    s_slots = bits;

    if (api) {
        uint32_t size = sizeof state;
        memcpy(s_save_bytes, state, sizeof state);

        if (s_order_count > 0) {
            const uint32_t head[2] = {ORDER_MAGIC, s_order_count};
            memcpy(s_save_bytes + 16, head, sizeof head);
            memcpy(s_save_bytes + 24, s_order, 2u * s_order_count);
            size = 24u + 2u * s_order_count;
        }

        api->save_data_set(s_mod, s_save_bytes, size);
    }

    if (tag_ours(get32(MARK_TAG))) {
        set32(SLOT_BITS, (uint32_t)bits);
        set32(SLOT_BITS + 4u, (uint32_t)(bits >> 32));
    }
}

/* ---- what is had ---- */

/* Whether place i is the mod's to give: shuffled. */
static int live(size_t i) {
    return s_plan.shuffled[i];
}

/* The parts' bytes, from the first (Smolg's): ArchipelagoRAC2's hypnomatic_part1..3. */
static const uint8_t k_part_at[R2_PART_COUNT] = {0, 2, 5};

static int had(int location) {
    const r2_location* l = &r2_locations[location];

    switch (l->kind) {
        case R2K_PLATINUM:
            return *byte_at(s_disc->platinum + l->key) != 0;
        case R2K_CHALLENGE:
            return *byte_at(
                       s_disc->challenges + (uint32_t)(l->key / 3) * 5u + (uint32_t)(l->key % 3)
                       + 1u
                   )
                   != 0;
        case R2K_RACE: /* the race's win count (Barlow's from +0x4D, Joba's from +0x57) */
            return *byte_at(PROGRESS + (l->key < 4 ? 0x4Du : 0x57u) + (uint32_t)(l->key % 4) + 1u)
                   != 0;
        case R2K_ARENA: /* the challenge's win count, a byte of the story's */
            return *byte_at(PROGRESS + l->key) != 0;
        case R2K_NANOTECH:
            return *byte_at(s_disc->nanotech + l->key) != 0;
        case R2K_PART:
        case R2K_MEGACORP:
        case R2K_GADGETRON:
        case R2K_COORD:
            return s_slot_bit[location] >= 0 && ((slots() >> s_slot_bit[location]) & 1u);
        default:
            return s_mark_bit[location] >= 0 && ((get32(MARK_BITS) >> s_mark_bit[location]) & 1u);
    }
}

static void mark_bits_set(uint32_t bit) {
    set32(MARK_BITS, get32(MARK_BITS) | (1u << bit));
}

static void mark_had(int location) {
    if (!tag_ours(get32(MARK_TAG))) {
        if (get32(MARK_TAG) != 0) {
            log_line(OPENRAC_LOG_WARN, "item randomizer: this game was played with another seed");
        }

        set32(MARK_TAG, seed_tag());
    }

    if (s_mark_bit[location] >= 0) {
        mark_bits_set((uint32_t)s_mark_bit[location]);
    }

    if (s_slot_bit[location] >= 0) {
        slots_write(slots() | ((uint64_t)1 << s_slot_bit[location]));
    }
}

/* Whether the player holds item from a place had (the game's own owned byte aside). */
static int reward_had(int item) {
    for (size_t i = 0; i < r2_location_count; ++i) {
        const r2_reward r = s_plan.reward[i];

        if (live(i) && r.kind == R2R_ITEM && r.value == item && had((int)i)) {
            return 1;
        }
    }

    return 0;
}

/* How many rewards of kind the player has had. */
static int rewards_had(int kind) {
    int n = 0;

    for (size_t i = 0; i < r2_location_count; ++i) {
        n += live(i) && s_plan.reward[i].kind == kind && had((int)i);
    }

    return n;
}

/* Whether weapon is one of the seed's two starting weapons. */
static int starting(int item) {
    return item == s_plan.start[0] || item == s_plan.start[1];
}

/* The tutorial's Lancer or Gravity Bomb that is not the player's: the seed starts with other
 * weapons and the pool has not given it. The game gives them at a new game's start (Item_Give) and
 * may again later, on any level, so they are refused wherever they come from. */
static int tutorial_not_ours(int item) {
    return (item == R2_LANCER || item == R2_GRAVITY_BOMB)
           && r2_start_choice(&s_plan.settings) != R2_START_VANILLA && !starting(item)
           && !reward_had(item);
}

/* Whether the player has planet's coordinates from the seed: a start, or a place had. */
static int planet_had(int planet) {
    if (planet < 0 || planet >= 32) {
        return 0;
    }

    if (s_plan.start_planets & R2_PLANET(planet)) {
        return 1;
    }

    for (size_t i = 0; i < r2_location_count; ++i) {
        const r2_reward r = s_plan.reward[i];

        if (live(i) && r.kind == R2R_COORD && r.value == planet && had((int)i)) {
            return 1;
        }
    }

    return 0;
}

/* ---- stand-ins ---- */

static void standins_show(int real) {
    for (int i = 0; i < s_standin_count; ++i) {
        const standin* st = &s_standins[i];
        *owned(st->item) = real ? st->real : (uint8_t)had(s_location_of[st->item]);
    }
}

static void standins_read(void) {
    for (int i = 0; i < s_standin_count; ++i) {
        s_standins[i].real = *owned(s_standins[i].item);
    }
}

/* ---- giving ---- */

static int s_notice_ticks;

static void notice(const char* text) {
    char line[NOTICE_SIZE];
    snprintf(line, sizeof line, "Item randomizer: %s", text);
    log_line(OPENRAC_LOG_INFO, line);

    if (s_api->play_notice != NULL) {
        s_api->play_notice(s_mod, line);
        s_notice_ticks = strcmp(s_api->version, "pal") == 0 ? 150 : 180;
    }
}

static void give_item(int item);
static void check(int i);

static void give_item(int item) {
    if (s_give == NULL || item <= 0 || item >= R2_ITEM_COUNT) {
        return;
    }

    standins_show(1);
    s_giving = 1;
    s_give(item);
    s_giving = 0;
    standins_read();
    standins_show(0);
}

/* The OmniWrench's level for the upgrades had: 10000 (0x4A), then 12000 (0x4B). */
static void wrench_hold(void) {
    const int n = rewards_had(R2R_WRENCH);
    uint8_t* w = byte_at(s_disc->subid + WRENCH_RECORD);
    const uint8_t level = n >= 2 ? 0x4Bu : 0x4Au;

    if (n > 0 && *w < level) {
        *w = level;
    }
}

static void give_reward(r2_reward r) {
    switch (r.kind) {
        case R2R_ITEM:
            give_item(r.value);
            break;
        case R2R_BOLTS: {
            // A fifth of the player's bolts, at least 10,000 (APRac2's bolt pack).
            int64_t bolts = (int32_t)get32(s_disc->bolts);
            const int64_t more = bolts / 5 > 10000 ? bolts / 5 : 10000;
            bolts += more;
            set32(s_disc->bolts, (uint32_t)(bolts > 0x7FFFFFFF ? 0x7FFFFFFF : bolts));
            break;
        }
        case R2R_COORD:
            if (s_unlock != NULL) {
                s_giving = 1;
                s_unlock(r.value);
                s_giving = 0;
            }

            break;
        case R2R_WRENCH:
            wrench_hold();
            break;
        default:
            break; /* a platinum bolt, a boost, a part: the count the game reads has it now */
    }
}

static void tell(int i) {
    char text[NOTICE_SIZE], reward[48];
    r2_reward_name(s_plan.reward[i], reward, sizeof reward);
    snprintf(text, sizeof text, "%s (%s)", reward, r2_locations[i].name);
    notice(text);
    // For the mod's page in the launcher: what came from where, the newest first.
    rando_note_received(
        RANDO_RECEIVED_FILE_RAC2, RANDO_RECEIVED_STORE_RAC2, s_code, r2_locations[i].name, reward
    );
}

/* Place i had now: mark it and give its reward. */
static void check(int i) {
    mark_had(i);
    give_reward(s_plan.reward[i]);
    tell(i);
}

static void give_hook(int32_t id) {
    const int replaying = s_api->party_replaying != NULL && s_api->party_replaying();

    if (s_giving || replaying || !rando_on() || id <= 0 || id >= R2_ITEM_COUNT) {
        s_give(id);
        return;
    }

    // The tutorial's weapons are not the player's but for the seed's starting two.
    if (tutorial_not_ours(id)) {
        return;
    }

    if (s_location_of[id] < 0) {
        s_give(id);
        return;
    }

    const int i = s_location_of[id];

    if (!had(i)) {
        check(i);
    }
}

/* A landing (landing_hide): the item whose byte is hidden, and the player's. */
static int s_landing_hidden;
static int s_landing_item = -1;
static uint8_t s_landing_real;

static int real_owned(int item) {
    if (item == s_landing_item && s_landing_hidden) {
        return s_landing_real;
    }

    for (int k = s_standin_count - 1; k >= 0; --k) {
        if (s_standins[k].item == item) {
            return s_standins[k].real;
        }
    }

    return *owned(item);
}

/* A shuffled weapons vendor on screen (its menu 5; +0x50 0 a weapons vendor, +0x744 0 Megacorp's). */
static int vendor_shuffled_open(void) {
    const uint32_t root = s_disc->vendor;

    if ((int32_t)get32(s_disc->screen) != 5 || field32(root, 0x50) != 0) {
        return 0;
    }

    return (s_plan.settings.rac2 & (field32(root, 0x744) != 0 ? R2O_GADGETRON : R2O_MEGACORP)) != 0;
}

/* An item the hand holds (its record's +0xC is 0): a giver's equip may hand a reward over only
 * then. The boots (Gravity, Grind, Glider, Charge), the packs and Levitator, and the Mapper and Box
 * Breaker are worn or kept: not put on him in place of the item a giver gives. */
static int in_hand(int id) {
    switch (id) {
        case R2_HELI_PACK:
        case R2_THRUSTER_PACK:
        case R2_HYDRO_PACK:
        case R2_MAPPER:
        case R2_LEVITATOR:
        case R2_GRAVITY_BOOTS:
        case R2_GRINDBOOTS:
        case R2_GLIDER:
        case R2_BOX_BREAKER:
        case R2_CHARGE_BOOTS:
            return 0;
        default:
            return 1;
    }
}

static int32_t equip_hook(int32_t id) {
    const int replaying = s_api->party_replaying != NULL && s_api->party_replaying();

    // A shuffled vendor's purchase is not put in his hand (as APRac2 has it: the vendor's confirm
    // menu equips nothing), whatever the slot gave.
    if (!replaying && rando_on() && vendor_shuffled_open()) {
        return 0;
    }

    // The game equips the tutorial's weapons with its gives (a new game, the Ship Shack's load):
    // one that is not the player's is not put in his hand.
    if (!s_giving && !replaying && rando_on() && tutorial_not_ours(id)) {
        return 0;
    }

    if (s_giving || replaying || !rando_on() || id <= 0 || id >= R2_ITEM_COUNT
        || s_location_of[id] < 0 || real_owned(id)) {
        return s_equip(id);
    }

    const r2_reward r = s_plan.reward[s_location_of[id]];

    if (r.kind == R2R_ITEM && r.value != id && real_owned(r.value) && in_hand(r.value)) {
        return s_equip(r.value);
    }

    return 0;
}

/* The platinum bolts the player has: those had as rewards. */
static int32_t platinum_hook(void) {
    if (!rando_on() || !(s_plan.settings.rac2 & R2O_PLATINUM)) {
        return s_platinum();
    }

    int32_t n = 0;

    for (size_t i = 0; i < r2_location_count; ++i) {
        if (live(i) && s_plan.reward[i].kind == R2R_PLATINUM && had((int)i)) {
            ++n;
        }
    }

    return n < PLATINUM_MAX ? n : PLATINUM_MAX;
}

/* ---- Nanotech Boosts, Hypnomatic Parts and the OmniWrench's sellers ---- */

static void (*s_progress)(void);
static void (*orig_part)(uint32_t);
static void (*orig_tabora_wrench)(uint32_t);
static void (*orig_prison_wrench)(uint32_t);

/* Shows the first n of count bytes at address on, the rest off; real keeps what was there. */
static void bytes_show(uint32_t address, const uint8_t* at, int count, int n, uint8_t* real) {
    for (int k = 0; k < count; ++k) {
        uint8_t* b = byte_at(address + (at ? at[k] : (uint32_t)k));
        real[k] = *b;
        *b = (uint8_t)(k < n);
    }
}

static void bytes_put(uint32_t address, const uint8_t* at, int count, const uint8_t* real) {
    for (int k = 0; k < count; ++k) {
        *byte_at(address + (at ? at[k] : (uint32_t)k)) = real[k];
    }
}

static void progression_lift(void); /* rac2_tweaks.inc */
static void progression_drop(void);

/* The hero's collection progress: the boosts counted are those had as rewards; the held weapon's
 * level-up the game's, with its animation (Extended Weapon Progression, progression_lift). */
static void progress_hook(void) {
    if (!rando_on()) {
        s_progress();
        return;
    }

    uint8_t real[R2_NANOTECH_COUNT];
    bytes_show(s_disc->nanotech, NULL, R2_NANOTECH_COUNT, rewards_had(R2R_NANOTECH), real);
    progression_lift();
    s_progress();
    progression_drop();
    bytes_put(s_disc->nanotech, NULL, R2_NANOTECH_COUNT, real);
}

/* The hero's update (rac2.player.update): his state machine lets him hover and glide with a pack
 * on his back (any but the Hydro-Pack) only while the Heli-Pack is owned, so the Thruster-Pack had
 * without it would not hover. While it runs, the Heli-Pack shows owned then (as the item
 * randomizer does in RAC1), and is the player's again after. */
/* Clank's pack is the hero's equipment slot 3: the menu's choice (g_menu_choice_table[3], the
 * weapon in hand's table + 12) is what a level's start puts on his back, or with none the
 * Thruster-Pack when g_player_stats[9] is set (he wore it) and the Heli-Pack else. A Thruster-Pack
 * had without the Heli-Pack left him with the Heli-Pack on his back, and with the Heli-Pack shown
 * owned while the hero's update runs, its own moves worked. So while the Thruster-Pack is had
 * without the Heli-Pack, the Heli-Pack is his pack nowhere: not the choice, not the one the
 * Hydro-Pack gives back (previous[3]), and worn now it is swapped as the game swaps it (request[3],
 * its update's own path). The pack worn is the slot's own item (slots[3], its item at +0x1338), not
 * current[3]: a level begun with no pack chosen (Clank off, before the Thruster-Pack was had) makes
 * the slot with the Heli-Pack and leaves current[3] 0. The game may also take a request (current[3]
 * the Thruster-Pack) and drop its swap while the slot is busy, and then ignores every request for the
 * pack it holds as current: current[3] is the pack worn again and the request made again. Not while
 * the slot swaps (its mode at +0x1334 3, not 2). g_hero_state is clank_off - 0x24FC; its request[3],
 * current[3] and previous[3] at +0x22D4, +0x22F0 and +0x230C; g_player_stats[9] is the multiplier's
 * byte - 1. */
#define PACK_HELI 2
#define PACK_THRUSTER 3

static void thruster_worn(void) {
    const uint32_t hero = s_disc->clank_off - 0x24FCu;
    const uint32_t choice = s_disc->equipped + 12u;

    if (get32(choice) == PACK_HELI) {
        set32(choice, PACK_THRUSTER);
    }

    if (get32(hero + 0x230Cu) == PACK_HELI) {
        set32(hero + 0x230Cu, PACK_THRUSTER);
    }

    if (*byte_at(s_disc->clank_off) == 0 && get32(hero + 0x1338u) == PACK_HELI
        && get32(hero + 0x1334u) == 2 && get32(hero + 0x22D4u) == 0) {
        if (get32(hero + 0x22F0u) == PACK_THRUSTER) {
            set32(hero + 0x22F0u, PACK_HELI);
        }

        set32(hero + 0x22D4u, PACK_THRUSTER);
    }

    *byte_at(s_disc->multiplier - 1u) = 1;
}

static void (*s_hero_update)(void);

static void hero_update_hook(void) {
    uint8_t* heli = owned(R2_HELI_PACK);
    const int borrow = rando_on() && *owned(R2_THRUSTER_PACK) && !*heli;

    if (borrow) {
        thruster_worn();
        *heli = 1;
    }

    s_hero_update();

    if (borrow) {
        *heli = 0;
    }
}

/* Aranos Prison's plumber (item_seller_update, rac2.moby.prison_plumber.update): he sells the Qwark
 * Statuette by writing its owned byte himself, which is also his "bought" byte (he is gone at a
 * level's start once it is set). While his update runs the byte shows his place had; a purchase (it
 * set now) is his place had, its reward given, and the byte is the player's again. */
static void (*s_plumber)(int32_t moby);

static void plumber_hook(int32_t moby) {
    const int i = s_location_of[R2_QWARK_STATUETTE];

    if (!rando_on() || i < 0 || !s_plan.shuffled[i]) {
        s_plumber(moby);
        return;
    }

    uint8_t* statuette = owned(R2_QWARK_STATUETTE);
    const uint8_t real = *statuette;
    const int was = had(i);
    *statuette = (uint8_t)was;
    s_plumber(moby);
    const int bought = *statuette != 0 && !was;
    *statuette = real;

    if (bought) {
        check(i);
    }
}

/* A part's pickup: a Hypnomatic had does not hide it. */
static void hook_part(uint32_t moby) {
    if (!rando_on()) {
        orig_part(moby);
        return;
    }

    uint8_t* h = owned(R2_HYPNOMATIC);
    const uint8_t real = *h;
    *h = 0;
    orig_part(moby);
    *h = real;
}

/* A wrench seller: the record shows the level it sells from, or once its place is had the one it
 * sells; a sale is that place had. */
static void wrench_seller(void (*original)(uint32_t), uint32_t moby, int key) {
    const int i = s_wrench_of[key];

    if (!rando_on() || i < 0) {
        original(moby);
        return;
    }

    uint8_t* w = byte_at(s_disc->subid + WRENCH_RECORD);
    const uint8_t real = *w;
    const int was = had(i);
    const uint8_t shown = key == 0 ? (was ? 0x4Au : 0x0Au) : (was ? 0x4Bu : 0x4Au);
    *w = shown;
    original(moby);
    const int sold = *w != shown;
    *w = real;

    if (sold && !was) {
        check(i);
    }
}

static void hook_tabora_wrench(uint32_t moby) {
    wrench_seller(orig_tabora_wrench, moby, 0);
}

static void hook_prison_wrench(uint32_t moby) {
    wrench_seller(orig_prison_wrench, moby, 1);
}

/* ---- the givers' updates ---- */

/* The items the giver whose update runs gives (rac2_text.inc names their rewards), or null. */
static const int* s_giving_items;
static int s_giving_count;

/* The level's mobys' array (a moby is 0x100 bytes, at its slot's place), as a giver's update in this
 * load had it: its address less its slot's. joba_locks reaches a lock by its slot through it. */
static uint32_t s_tick_loads = 0xFFFFFFFFu; /* each_tick's last load count */
static uint32_t s_moby_base;
static uint32_t s_moby_base_loads = 0xFFFFFFFFu;

static void moby_base_note(uint32_t moby) {
    const int slot = s_api->moby_slot_of != NULL ? s_api->moby_slot_of(moby) : -1;

    if (slot >= 0) {
        s_moby_base = moby - (uint32_t)slot * 0x100u;
        s_moby_base_loads = s_tick_loads;
    }
}

static void giver(void (*original)(uint32_t), uint32_t moby, const int* items, int count) {
    moby_base_note(moby);

    if (!rando_on()) {
        original(moby);
        return;
    }

    const int base = s_standin_count;

    for (int k = 0; k < count && s_standin_count < MAX_STANDINS; ++k) {
        if (s_location_of[items[k]] < 0) {
            continue;
        }

        s_standins[s_standin_count].item = items[k];
        s_standins[s_standin_count].real = *owned(items[k]);
        *owned(items[k]) = (uint8_t)had(s_location_of[items[k]]);
        ++s_standin_count;
    }

    const int* giving = s_giving_items;
    const int giving_count = s_giving_count;
    s_giving_items = items;
    s_giving_count = count;
    original(moby);
    s_giving_items = giving;
    s_giving_count = giving_count;

    for (int k = s_standin_count - 1; k >= base; --k) {
        *owned(s_standins[k].item) = s_standins[k].real;
    }

    s_standin_count = base;
}

#define GIVER(name, ...)                                                                           \
    static void (*orig_##name)(uint32_t);                                                          \
    static void hook_##name(uint32_t moby) {                                                       \
        static const int items[] = {__VA_ARGS__};                                                  \
        giver(orig_##name, moby, items, (int)(sizeof items / sizeof items[0]));                    \
    }

/* Oozla's Dynamo pickup locks Ratchet (his state 0x6F) as it gives the item, then starts the scene
 * that shows how the Dynamo is used, whose end is all that lets him move again. It starts the scene
 * only while the hint controller's (class 3107, the moby its pvars' +0xC names) +0x3C is 0: the
 * controller sets it at a level's start when the Dynamo is owned or its hint was seen, since the
 * game has no pickup then. The randomizer's is there all the same, and left him unable to move. So
 * it is 0 while the pickup's item is being given (its state 2), and the scene plays. */
#define HINT_CONTROLLER_CLASS 3107
#define HINT_DYNAMO_SHOWN 0x3Cu

static void dynamo_scene_ready(uint32_t pickup) {
    if (s_moby_base == 0 || s_moby_base_loads != s_tick_loads || *byte_at(pickup + 0x20u) != 2) {
        return;
    }

    const uint32_t vars = get32(pickup + 0x68u);
    const int32_t index = vars != 0 ? (int32_t)get32(vars + 0xCu) : -1;

    if (index < 0 || index >= 0x1000) {
        return;
    }

    const uint32_t controller = s_moby_base + (uint32_t)index * 0x100u;
    int16_t oclass;
    memcpy(&oclass, byte_at(controller + 0xAAu), 2);

    if (oclass == HINT_CONTROLLER_CLASS && get32(controller + 0x68u) != 0) {
        set32(get32(controller + 0x68u) + HINT_DYNAMO_SHOWN, 0);
    }
}

static void (*orig_Moby_DynamoPickup_Update)(uint32_t);
static void hook_Moby_DynamoPickup_Update(uint32_t moby) {
    static const int items[] = {R2_DYNAMO};

    if (rando_on()) {
        moby_base_note(moby);
        dynamo_scene_ready(moby);
    }

    giver(orig_Moby_DynamoPickup_Update, moby, items, 1);
}

GIVER(Moby_TractorBeamSeller_Update, R2_TRACTOR_BEAM)
GIVER(Moby_BoxBreakerPickup_Update, R2_BOX_BREAKER)
GIVER(Moby_ThermanatorSeller_Update, R2_THERMANATOR)
GIVER(Moby_TodanoTrader_Update, R2_ARMOR_MAGNETIZER)

/* Endako's rescue of Clank (Moby_EndakoRescue_Update) writes the Heli-Pack's and the Thruster-Pack's
 * owned bytes itself, not through the give. While it runs each shows had when its place is (as a
 * giver's); a byte it raises is that place had now. The player's own pack (another place's reward)
 * is his again after: owning it is not the rescue. */
static void (*orig_Moby_EndakoRescue_Update)(uint32_t);

static void hook_endako_rescue(uint32_t moby) {
    static const int items[] = {R2_HELI_PACK, R2_THRUSTER_PACK};

    if (!rando_on()) {
        orig_Moby_EndakoRescue_Update(moby);
        return;
    }

    int place[2];
    uint8_t real[2], fresh[2], shown[2];

    for (int k = 0; k < 2; ++k) {
        const int i = s_location_of[items[k]];
        place[k] = i >= 0 && r2_locations[i].kind == R2K_DIRECT ? i : -1;
        real[k] = *owned(items[k]);
        fresh[k] = *byte_at(NEW_FLAG + (uint32_t)items[k]);
        shown[k] = place[k] >= 0 ? (uint8_t)had(place[k]) : real[k];
        *owned(items[k]) = shown[k];
    }

    orig_Moby_EndakoRescue_Update(moby);

    for (int k = 0; k < 2; ++k) {
        const int raised = *owned(items[k]) > shown[k];

        if (place[k] < 0) {
            continue; /* not shuffled: the game's own */
        }

        *owned(items[k]) = real[k];
        *byte_at(NEW_FLAG + (uint32_t)items[k]) = fresh[k];

        if (raised && !had(place[k])) {
            check(place[k]);
        }
    }
}

/* Todano's trader (UpdateTodanoItemTradeNpc): the Qwark Statuette for the Armor Magnetizer. His update
 * is a giver's (the magnetizer shown had when his place is: he is gone then); the trade takes the
 * statuette (its owned byte cleared before GiveInventoryItem), which the player keeps here, as
 * ArchipelagoRAC2 has it: a trade is a place, not a use of an item of the pool. */
static void hook_todano_trader(uint32_t moby) {
    const uint8_t statuette = *owned(R2_QWARK_STATUETTE);
    hook_Moby_TodanoTrader_Update(moby);

    if (rando_on() && statuette && !*owned(R2_QWARK_STATUETTE)) {
        *owned(R2_QWARK_STATUETTE) = statuette;
    }
}

/* Barlow's elevator up to the Thermanator's area, as the player's own Thermanator has it: up while
 * the Thermanator is owned (the game's own: until its challenge is done), down while it is not,
 * though the inventor's place was bought. The inventor (UpdateBarlowItemVendor, its update under
 * the giver above: the Thermanator shown owned when its place was bought) raises it at a level's
 * start when the Thermanator is owned, and after a purchase: the elevator's moby (the inventor's
 * vars +0x124, a slot of the level's mobys) to state 2, its vars +0x9C to 0, its collected flags
 * and its nibble cleared. After the inventor's update, the elevator is put back as it was when the
 * Thermanator is not the player's, and raised as the game raises it when it is and the place was
 * not bought (the game would not, then). Any of those changed is a raise: the elevator's resting
 * state may be 2 already, its +0x9C what holds it. The purchase also sets the trigger byte (+0xBC)
 * of the inventor's group's mobys (moby_set_byte_on_group) and of its vars +0x128's moby: those are
 * put back too, every moby's that the update changed. */
typedef struct elevator_state {
    uint32_t base, moby, vars;
    int uid;
    uint8_t state, a, b, nibble;
    int32_t x9c;
} elevator_state;

/* The elevator's fields as they are now (its moby, vars and uid found already). */
static void elevator_read(elevator_state* e) {
    e->state = *byte_at(e->moby + 0x20u);
    e->x9c = e->vars != 0 ? (int32_t)get32(e->vars + 0x9Cu) : 0;
    e->a = e->uid >= 0 ? *field_at(s_disc->collected_a, 0x464 + e->uid) : 0;
    e->b = e->uid >= 0 ? *field_at(s_disc->collected_b, 0x464 + e->uid) : 0;
    e->nibble =
        e->uid >= 0
            ? *field_at(s_disc->nibbles, (e->uid >> 1) + ((int32_t)get32(s_disc->map_index) << 10))
            : 0;
}

/* The level's moby array (the game's pool, which the inventor's vars index), from the disc's moby
 * table, or else from the inventor's slot (only while the inventor is live: OpenRAC knows no slot of
 * a moby the game deleted); its count then the slots the host knows from 0 and at least every slot
 * the inventor names (itself, the elevator, its vars +0x128's moby). */
static const bn_disc* s_boldan_disc;

static int elevator_pool(uint32_t inventor, uint32_t* base, uint32_t* count) {
    uint32_t first = 0, n = 0;

    if (s_boldan_disc != NULL
        && bn_mobys(s_api->memory, s_api->relocate_data(s_boldan_disc->moby_table), &first, &n)
        && inventor >= first && inventor < first + n * 0x100u && (inventor - first) % 0x100u == 0) {
        *base = first;
        *count = n;
        return 1;
    }

    const int self = s_api->moby_slot_of != NULL ? s_api->moby_slot_of(inventor) : -1;

    if (self < 0) {
        return 0;
    }

    *base = inventor - (uint32_t)self * 0x100u;
    const uint32_t vars = get32(inventor + 0x68u);
    uint32_t slots = 0;

    while (slots < 0x1000u && s_api->moby_slot_of(*base + slots * 0x100u) == (int)slots) {
        ++slots;
    }

    const int32_t named[3] = {self, (int32_t)get32(vars + 0x124u), (int32_t)get32(vars + 0x128u)};

    for (int k = 0; k < 3; ++k) {
        if (named[k] >= 0 && named[k] < 0x1000 && (uint32_t)named[k] + 1u > slots) {
            slots = (uint32_t)named[k] + 1u;
        }
    }

    *count = slots;
    return 1;
}

/* Taken before the inventor's update, while it is live: its update deletes it (moby_mark_spawned,
 * state 0xFD) after a purchase and at a level's start once the Thermanator is shown owned. */
static int elevator_of(uint32_t inventor, elevator_state* e, uint32_t* count) {
    const uint32_t vars = get32(inventor + 0x68u);
    const int32_t index = vars != 0 ? (int32_t)get32(vars + 0x124u) : -1;

    if (index < 0 || index > 0x1000 || !elevator_pool(inventor, &e->base, count)
        || (uint32_t)index >= *count) {
        return 0;
    }

    e->moby = e->base + (uint32_t)index * 0x100u;
    e->vars = get32(e->moby + 0x68u);
    int16_t uid;
    memcpy(&uid, byte_at(e->moby + 0xB2u), 2);
    e->uid = uid;
    elevator_read(e);
    return 1;
}

static void elevator_put(const elevator_state* e) {
    *byte_at(e->moby + 0x20u) = e->state;

    if (e->vars != 0) {
        set32(e->vars + 0x9Cu, (uint32_t)e->x9c);
    }

    if (e->uid >= 0) {
        *field_at(s_disc->collected_a, 0x464 + e->uid) = e->a;
        *field_at(s_disc->collected_b, 0x464 + e->uid) = e->b;
        *field_at(s_disc->nibbles, (e->uid >> 1) + ((int32_t)get32(s_disc->map_index) << 10)) =
            e->nibble;
    }
}

static int elevator_same(const elevator_state* a, const elevator_state* b) {
    return a->state == b->state && a->x9c == b->x9c && a->a == b->a && a->b == b->b
           && a->nibble == b->nibble;
}

/* The level's mobys' trigger bytes (+0xBC), in the array's first `count` slots (a deleted moby's
 * too). Their count. */
#define TRIGGER_SLOTS 0x1000
static uint8_t s_triggers[TRIGGER_SLOTS];

static int triggers_take(uint32_t base, uint32_t count) {
    int n = 0;

    for (; n < TRIGGER_SLOTS && (uint32_t)n < count; ++n) {
        s_triggers[n] = *byte_at(base + (uint32_t)n * 0x100u + 0xBCu);
    }

    return n;
}

static void triggers_put(uint32_t base, int n) {
    for (int k = 0; k < n; ++k) {
        *byte_at(base + (uint32_t)k * 0x100u + 0xBCu) = s_triggers[k];
    }
}

static void elevator_raise(elevator_state e) {
    e.state = 2;
    e.x9c = 0;
    e.a = 0;
    e.b = 0;
    e.nibble = (uint8_t)(e.nibble & ((e.uid & 1) ? 0x8Fu : 0xF8u));
    elevator_put(&e);
}

static void hook_thermanator_seller(uint32_t moby) {
    const int i = s_location_of[R2_THERMANATOR];
    elevator_state before;
    uint32_t count = 0;

    if (!rando_on() || i < 0 || !elevator_of(moby, &before, &count)) {
        hook_Moby_ThermanatorSeller_Update(moby);
        return;
    }

    const int starting = *byte_at(moby + 0x20u) == 0; /* its first update of the level */
    const int triggers = triggers_take(before.base, count);
    hook_Moby_ThermanatorSeller_Update(moby);
    const int thermanator = *owned(R2_THERMANATOR) != 0;
    elevator_state after = before; /* the same elevator: the inventor may be deleted now */
    elevator_read(&after);
    elevator_state up = after;
    up.state = 2;
    up.x9c = 0;
    up.a = 0;
    up.b = 0;
    up.nibble = (uint8_t)(up.nibble & ((up.uid & 1) ? 0x8Fu : 0xF8u));

    if (!thermanator && !elevator_same(&after, &before)) {
        elevator_put(&before); /* bought, but no Thermanator: the elevator stays down */
        triggers_put(before.base, triggers);
    } else if (
        thermanator && starting && *byte_at(moby + 0x20u) != 0 && !had(i)
        && !elevator_same(&after, &up)
    ) {
        elevator_raise(after); /* a Thermanator from elsewhere: up, as the game has it */
    }
}

/* Barlow's level start into the Thermanator's area (with the Thermanator owned and its challenge not
 * done): the player's own Thermanator, as the elevator has it. */
static void (*orig_Moby_ThermanatorArea_Update)(uint32_t);

static void hook_Moby_ThermanatorArea_Update(uint32_t moby) {
    orig_Moby_ThermanatorArea_Update(moby);
}
GIVER(Moby_SwingshotArea_Update, R2_SWINGSHOT)
GIVER(Moby_GliderPickup_Update, R2_GLIDER)
GIVER(Moby_LevitatorSeller_Update, R2_LEVITATOR)
GIVER(Moby_ChargeBootsRider_Update, R2_CHARGE_BOOTS)
GIVER(Moby_RaceController_Update, R2_CHARGE_BOOTS)
GIVER(Moby_MapperReturn_Update, R2_MAPPER)
GIVER(Moby_HypnomaticMaker_Inner, R2_HYPNOMATIC)

/* The Hypnotist: the parts it sees are those had as rewards. */
static void (*orig_Moby_HypnomaticMaker_Update)(uint32_t);

static void hook_Moby_HypnomaticMaker_Update(uint32_t moby) {
    orig_Moby_HypnomaticMaker_Inner = orig_Moby_HypnomaticMaker_Update;

    if (!rando_on()) {
        orig_Moby_HypnomaticMaker_Update(moby);
        return;
    }

    uint8_t real[R2_PART_COUNT];
    bytes_show(s_disc->parts, k_part_at, R2_PART_COUNT, rewards_had(R2R_PART), real);
    hook_Moby_HypnomaticMaker_Inner(moby);
    bytes_put(s_disc->parts, k_part_at, R2_PART_COUNT, real);
}

typedef struct giver_hook {
    const char* name;
    void* replacement;
    void** original;
} giver_hook;

#define G(name, id) {"rac2.moby." id ".update", (void*)hook_##name, (void**)&orig_##name}
static const giver_hook k_givers[] = {
    G(Moby_DynamoPickup_Update, "dynamo_pickup"),
    G(Moby_TractorBeamSeller_Update, "tractor_beam_seller"),
    G(Moby_BoxBreakerPickup_Update, "box_breaker_pickup"),
    {"rac2.moby.thermanator_seller.update",
     (void*)hook_thermanator_seller,
     (void**)&orig_Moby_ThermanatorSeller_Update},
    {"rac2.moby.todano_trader.update",
     (void*)hook_todano_trader,
     (void**)&orig_Moby_TodanoTrader_Update},
    G(Moby_ThermanatorArea_Update, "thermanator_area"),
    G(Moby_SwingshotArea_Update, "swingshot_area"),
    G(Moby_GliderPickup_Update, "glider_pickup"),
    G(Moby_LevitatorSeller_Update, "levitator_seller"),
    G(Moby_ChargeBootsRider_Update, "charge_boots_rider"),
    G(Moby_RaceController_Update, "race_controller"),
    G(Moby_MapperReturn_Update, "mapper_return"),
    G(Moby_HypnomaticMaker_Update, "hypnomatic_maker"),
    {"rac2.moby.hypnomatic_part.update", (void*)hook_part, (void**)&orig_part},
    {"rac2.moby.tabora_wrench.update", (void*)hook_tabora_wrench, (void**)&orig_tabora_wrench},
    {"rac2.moby.prison_wrench.init", (void*)hook_prison_wrench, (void**)&orig_prison_wrench},
    {"rac2.moby.endako_rescue.update",
     (void*)hook_endako_rescue,
     (void**)&orig_Moby_EndakoRescue_Update},
};

static int need_hook(
    const openrac_api* api,
    openrac_mod* mod,
    const char* id,
    const char* sig,
    void* replacement,
    void** original,
    const char* setting
);

/* A hook point the mod can do without: 1 taken, 0 not (*original null). OpenRAC fails a mod that asks
 * for a hook point it lacks, though the mod plays on without it, so the mod asks hook_entry first
 * (mod API 1.21): null there is a hook point this OpenRAC lacks, and it is not asked for. */
static int try_hook(
    const openrac_api* api,
    openrac_mod* mod,
    const char* id,
    const char* sig,
    void* replacement,
    void** original
) {
    *original = NULL;

    if (api->api_minor >= 21 && api->hook_entry != NULL && api->hook_entry(id, sig) == NULL) {
        return 0;
    }

    if (api->hook(mod, id, sig, replacement, original) != OPENRAC_HOOK_OK) {
        *original = NULL;
        return 0;
    }

    return 1;
}

static void start_give(void);

// clang-format off
/* These implementation includes depend on the declarations in the preceding files. */
#include "tables2.inc"
#include "rac2_vendor.inc"
#include "rac2_tweaks.inc"
#include "rac2_text.inc"
// clang-format on

/* ---- the Ship Shack's buttons ---- */

static ship_shortcut s_shack_keys;
static int s_shack_pending;

static int hero_alive(void) {
    openrac_pose pose;
    memset(&pose, 0, sizeof pose);
    pose.size = sizeof pose;
    return s_api->hero_pose == NULL
           || (s_api->hero_pose(&pose) == OPENRAC_HOOK_OK && pose.health > 0);
}

/* ---- Maktar's arena: the way out without the Electrolyzer ----
 *
 * The arena's controller (class 2905) puts the player who leaves its challenge menu (Triangle, in
 * its menu, states 6 and 7: arena_cancel_challenge_menu) on the bridges' side once the Electrolyzer's challenge
 * (challenge 0) is won, its win count in the story's byte 0x31; else by the taxi. The bridges need
 * the Electrolyzer. With that challenge won but the Electrolyzer not had (another place gave it),
 * the byte reads 0 while the menu is open and can take a Triangle (pressed within its 60 ticks,
 * PadPressedWithin(0x10, 0x3C)), from that press until the player is out: by the taxi. A Cross puts
 * the byte back before the game reads it, and Left and Right (the list's moves and its pick read the
 * byte too). With the
 * Electrolyzer, the game's own way: out by the bridges. */
#define ARENA_CONTROLLER_CLASS 2905
#define ARENA_MENU_STATE 6u /* and 7, the list */
#define ARENA_WON_BYTE 0x31u
#define ARENA_PRESS_TICKS 60u
#define ARENA_MOBYS 2048

/* Joba's Infiltrator locks (class 0xB29, infiltrator_lock_update): the one by the arena's way out
 * raises its force field after the Cage Match, and the Infiltrator may be anywhere in the seed. Each
 * lock's own byte of the nibble table (by its spawn id / 2 + the map << 10, as the lock reads it) is
 * marked solved, as the lock marks it when its puzzle is won: from its first update (state 0) the
 * lock is open (state 8) and its children (the field) are off. A lock that took its first update
 * unsolved and waits for the player (state 1) is put back to state 0, to open now. */
#define INFILTRATOR_LOCK_CLASS 0xB29

static void joba_locks(const openrac_play_status* st) {
    static openrac_moby mobys[ARENA_MOBYS];

    if (s_api->moby_list == NULL) {
        return;
    }

    const int base_known =
        s_moby_base != 0 && s_moby_base_loads == st->loads && s_api->moby_slot_of != NULL;
    int n = s_api->moby_list(mobys, ARENA_MOBYS);

    if (n > ARENA_MOBYS) {
        n = ARENA_MOBYS;
    }

    for (int k = 0; k < n; ++k) {
        if (mobys[k].oclass != INFILTRATOR_LOCK_CLASS || (mobys[k].flags & OPENRAC_MOBY_DEAD)) {
            continue;
        }

        const uint32_t lock = s_moby_base + (uint32_t)mobys[k].slot * 0x100u;
        const int at_lock = base_known && s_api->moby_slot_of(lock) == mobys[k].slot;
        int uid = -1;

        if (at_lock) {
            int16_t id;
            memcpy(&id, byte_at(lock + 0xB2u), 2);
            uid = id;
        } else if (s_api->api_minor >= 35 && s_api->moby_uid != NULL) {
            uid = s_api->moby_uid(mobys[k].slot);
        }

        if (uid < 0) {
            continue;
        }

        uint8_t* nibble =
            field_at(s_disc->nibbles, (uid >> 1) + ((int32_t)get32(s_disc->map_index) << 10));
        const unsigned solved = (uid & 1) ? (*nibble >> 4) & 7u : *nibble & 7u;

        if (solved == 0) {
            *nibble = (uint8_t)(*nibble + ((uid & 1) ? 0x10u : 0x01u));
            char line[96];
            snprintf(
                line, sizeof line, "item randomizer: Joba's Infiltrator lock %d marked open", uid
            );
            log_line(OPENRAC_LOG_INFO, line);
        }

        if (at_lock && *byte_at(lock + 0x20u) == 1) {
            *byte_at(lock + 0x20u) = 0;
        }
    }
}

/* ---- Item puzzles: won once started (the item_puzzles option) ----
 *
 * An Electrolyzer puzzle or an Infiltrator puzzle the player starts (Triangle at it) is won at once,
 * by the game's own win: nothing is solved before the player starts it, and its win does what a win
 * does (its count saved, what it opens opened, the camera and the hero given back).
 *   - The Electrolyzer board (class 2198, the same code in each level) plays in its state 6 and goes
 *     to state 8 when its gates are all through: state 8 counts it, sets off its linked mobys, puts
 *     the camera and the hero back and rests in state 5. A board in state 6 is put in state 8.
 *   - The Infiltrator lock's puzzle is the Infiltrator Ball (class 2856, UpdateTimedPathPuzzle),
 *     which runs while the hero is in the Infiltrator's mode: in its state 2 it waits for the
 *     player's next node, and with the route whole it goes to state 5, which after 120 ticks tells
 *     the lock it was won (g_scene_switch_moby), ends the mode and removes itself; the lock then
 *     opens and saves it. A ball in state 2 is put in state 5.
 * A moby is reached through the level's moby array (the reward models' pointer, 0x1B1B5C). */
#define BOARD_CLASS 2198
#define BOARD_PLAYING 6u
#define BOARD_WON 8u
#define BALL_CLASS 2856
#define BALL_WAITING 2u
#define BALL_WON 5u

static int s_item_puzzles; /* the option */

static uint32_t reward_model_address(void* context, uint32_t primary);

/* A moby's byte: the level's moby array is no global, so its addresses are not relocated. */
static uint8_t* moby_byte(uint32_t moby, uint32_t offset) {
    return (uint8_t*)OPENRAC_G(s_api, moby + offset);
}

/* moby_set_state(moby, state, -1): its last state, the new, the state timer, +0xBE bit 0. */
static void puzzle_state(uint32_t moby, uint8_t state) {
    *moby_byte(moby, 0x94u) = *moby_byte(moby, 0x20u);
    *moby_byte(moby, 0x20u) = state;
    memset(moby_byte(moby, 0x96u), 0, 2);
    *moby_byte(moby, 0xBEu) &= (uint8_t)~1u;
}

/* Each tick of a level, in any phase: the port tells an Electrolyzer board's play as a menu
 * (OPENRAC_PLAY_MENU). */
static void item_puzzles(void) {
    static openrac_moby mobys[ARENA_MOBYS];

    if (!s_item_puzzles || s_api->moby_list == NULL) {
        return;
    }

    /* The array's pointer: reward_model_address gives its place in this game, read as it is. */
    uint32_t base = 0;
    memcpy(&base, OPENRAC_G(s_api, reward_model_address(NULL, 0x1B1B5Cu)), 4);
    int n = s_api->moby_list(mobys, ARENA_MOBYS);

    if (n > ARENA_MOBYS) {
        n = ARENA_MOBYS;
    }

    for (int k = 0; base != 0 && k < n; ++k) {
        const int board = mobys[k].oclass == BOARD_CLASS && mobys[k].state == BOARD_PLAYING,
                  ball = mobys[k].oclass == BALL_CLASS && mobys[k].state == BALL_WAITING;

        if ((!board && !ball) || (mobys[k].flags & OPENRAC_MOBY_DEAD) || mobys[k].slot < 0) {
            continue;
        }

        const uint32_t at = base + (uint32_t)mobys[k].slot * 0x100u;
        int16_t oclass;

        if (at < base || at > 0x2000000u - 0x100u) {
            continue;
        }

        memcpy(&oclass, moby_byte(at, 0xAAu), 2);

        if (oclass != mobys[k].oclass || *moby_byte(at, 0x20u) != mobys[k].state) {
            continue; /* not the moby the array's slot holds */
        }

        puzzle_state(at, board ? BOARD_WON : BALL_WON);
        log_line(
            OPENRAC_LOG_INFO, board ? "item randomizer: an Electrolyzer puzzle started: won"
                                    : "item randomizer: an Infiltrator puzzle started: won"
        );
    }
}

static uint32_t s_arena_ticks;                  /* each_tick's count */
static uint32_t s_arena_triangle = 0x80000000u; /* the tick Triangle went down at */
static uint32_t s_arena_cross = 0x80000000u;    /* and Cross */
static uint8_t s_arena_buttons = 0xFF;          /* the last report's buttons (active low) */
static uint8_t s_arena_moves = 0xFF;            /* and its d-pad byte (Right 0x20, Left 0x80) */
static int s_arena_held = -1;                   /* the won byte while it reads 0, or -1 */
static uint32_t s_arena_told = 0xFFFFFFFFu;     /* the Triangle the log last told of */

/* The controller's state, or -1 with none in the level. */
static int arena_state(void) {
    static openrac_moby mobys[ARENA_MOBYS];

    if (s_api->moby_list == NULL) {
        return -1;
    }

    int n = s_api->moby_list(mobys, ARENA_MOBYS);

    if (n > ARENA_MOBYS) {
        n = ARENA_MOBYS;
    }

    for (int k = 0; k < n; ++k) {
        if (mobys[k].oclass == ARENA_CONTROLLER_CLASS && !(mobys[k].flags & OPENRAC_MOBY_DEAD)) {
            return (int)mobys[k].state;
        }
    }

    return -1;
}

static void arena_release(void) {
    if (s_arena_held >= 0) {
        uint8_t* won = byte_at(s_disc->progress + ARENA_WON_BYTE);

        if (*won == 0) {
            *won = (uint8_t)s_arena_held;
        }

        s_arena_held = -1;
    }
}

/* With a Triangle the menu can take (and no Cross it would take first), the challenge won and no
 * Electrolyzer: the won byte reads 0 while the menu is open, until the player is out. */
static void arena_check(int level) {
    const int wanted = level == R2_MAKTAR && rando_on()
                       && s_arena_ticks - s_arena_triangle <= ARENA_PRESS_TICKS
                       && s_arena_ticks - s_arena_cross > ARENA_PRESS_TICKS;

    if (!wanted) {
        arena_release();
        return;
    }

    const int state = arena_state();

    if (state != (int)ARENA_MENU_STATE && state != (int)ARENA_MENU_STATE + 1) {
        arena_release();

        if (s_arena_told != s_arena_triangle && state > 1) {
            char line[120];
            snprintf(
                line,
                sizeof line,
                "item randomizer: Maktar's arena: Triangle, its controller in state %d",
                state
            );
            log_line(OPENRAC_LOG_INFO, line);
            s_arena_told = s_arena_triangle;
        }

        return;
    }

    if (s_arena_held >= 0) {
        return;
    }

    uint8_t* won = byte_at(s_disc->progress + ARENA_WON_BYTE);

    if (*won == 0 || real_owned(R2_ELECTROLYZER)) {
        return;
    }

    s_arena_held = *won;
    *won = 0;

    if (s_arena_told != s_arena_triangle) {
        log_line(
            OPENRAC_LOG_INFO, "item randomizer: Maktar's arena: no Electrolyzer, out by the taxi"
        );
        s_arena_told = s_arena_triangle;
    }
}

static void arena_pad(const uint8_t* report, int size, int level) {
    if (size < 2) {
        return;
    }

    const uint8_t buttons = report[1];

    if (!(buttons & 0x40u) && (s_arena_buttons & 0x40u)) {
        s_arena_cross = s_arena_ticks;
        arena_release(); /* before the game reads the Cross: the list's pick */
    }

    const int moved = (~report[0] & 0xA0u & s_arena_moves) != 0;
    s_arena_moves = report[0];

    if (!(buttons & 0x10u) && (s_arena_buttons & 0x10u)) {
        s_arena_triangle = s_arena_ticks;
    }

    s_arena_buttons = buttons;

    if (moved) {
        arena_release(); /* Left or Right, this tick: the list's moves */
    } else {
        arena_check(level);
    }
}

/* At each tick's end: held on while the menu is open after a Triangle, else the byte as it was. */
static void arena_tick(void) {
    ++s_arena_ticks;
    arena_check(s_level);
}

static void pad_hook(void* user, int port, uint8_t* report, int size) {
    (void)user;

    if (port != 0) {
        return;
    }

    openrac_play_status st;
    memset(&st, 0, sizeof st);
    st.size = sizeof st;
    const int known = s_api->play_status(&st) == OPENRAC_HOOK_OK;
    const int allowed = known && st.phase == OPENRAC_PLAY_PLAYING && st.level >= 0
                        && st.level != R2_SHIP_SHACK && hero_alive();

    if (ship_shortcut_report(&s_shack_keys, report, size, allowed)) {
        s_shack_pending = 1;
    }

    arena_pad(report, size, known ? st.level : -1);
}

static void shack_tick(const openrac_play_status* st) {
    if (!s_shack_pending) {
        return;
    }

    s_shack_pending = 0;

    if (st->phase == OPENRAC_PLAY_PLAYING && st->level != R2_SHIP_SHACK && hero_alive()
        && s_api->play_travel != NULL
        && s_api->play_travel(s_mod, R2_SHIP_SHACK) == OPENRAC_HOOK_OK) {
        log_line(OPENRAC_LOG_INFO, "item randomizer: to Slim Cognito's Ship Shack");
    }
}

/* The seed's two starting weapons, where the player does not hold them. */
static void start_give(void) {
    for (int k = 0; k < 2; ++k) {
        if (*owned(s_plan.start[k]) == 0) {
            give_item(s_plan.start[k]);
        }
    }
}

/* ---- Start at the Ship Shack ----
 *
 * A game on Aranos (the tutorial) goes to Slim Cognito's Ship Shack: the tutorial's two weapons are
 * given (the seed's, or the Lancer and the Gravity Bomb), Oozla is put on the ship's map as the
 * tutorial's end puts it, and the hero flies there. A game that leaves Aranos for another level
 * anyway (the travel was refused) is sent to the Ship Shack from there. */

static int s_shack_start;
static int s_shack_from = -1;               /* the level of the tick before */
static uint32_t s_shack_sent = 0xFFFFFFFFu; /* the load the travel was asked at */

/* The game puts a planet on the ship's map: with Shuffle coordinates, a giver's place is had, and
 * a level's own load passes only for a planet whose coordinates the player has. */
static void unlock_hook(int32_t level) {
    if (s_giving || !(s_plan.settings.rac2 & R2O_COORDS) || !rando_on() || level < 0
        || level >= 32) {
        s_unlock(level);
        return;
    }

    openrac_play_status st;
    memset(&st, 0, sizeof st);
    st.size = sizeof st;
    const int loading = s_api->play_status(&st) == OPENRAC_HOOK_OK && st.level == level;

    if (loading) {
        if (level == R2_SHIP_SHACK || level == R2_ARANOS || planet_had(level)) {
            s_unlock(level);
        }

        return;
    }

    const int i = s_coord_of[level];

    if (i < 0) {
        s_unlock(level);
    } else if (!had(i)) {
        check(i);
    }
}

/* A coordinates place's scene (the game's item_reward_trigger_update) deletes itself, unplayed,
 * when its planet is on the ship's map already: a starting planet's, or one another place gave.
 * So on the level of a place not had, its planet's byte of the map is off (the scene then plays
 * and its unlock is that place had); elsewhere a planet the player has is on the map again. The
 * map's list of planets (the menu's order) is the game's own, but for map_mend's mending. */
static void (*s_trigger)(uint32_t moby);

/* Whether place i's scene runs on this level: its planet's, and for Maktar Nebula's jamming array
 * (Barlow's coordinates) the Jamming Array, a level of its own the challenge is flown to. */
static int scene_on(int i, int level) {
    const r2_location* l = &r2_locations[i];
    return l->level == level
           || (level == R2_JAMMING_ARRAY && l->level == R2_MAKTAR && l->key == R2_BARLOW);
}

/* With the reward trigger's hook point (rac2.moby.item_reward_trigger.update), the planet bytes of
 * this level's places not had are off only while a trigger's update runs, then as they were (or,
 * the place had now, the player's): the ship's map is never short of a planet. */
static void trigger_hook(uint32_t moby) {
    uint8_t was[32];
    uint32_t held = 0;

    if (rando_on() && (s_plan.settings.rac2 & R2O_COORDS)) {
        for (int p = 0; p < 32; ++p) {
            const int i = s_coord_of[p];

            if (i >= 0 && scene_on(i, s_level) && !had(i)) {
                uint8_t* on = byte_at(s_disc->map + (uint32_t)p);
                was[p] = *on;
                *on = 0;
                held |= 1u << p;
            }
        }
    }

    s_trigger(moby);

    for (int p = 0; held != 0 && p < 32; ++p) {
        if (!((held >> p) & 1u)) {
            continue;
        }

        uint8_t* on = byte_at(s_disc->map + (uint32_t)p);

        if (!had(s_coord_of[p])) {
            *on = was[p];
        } else if (*on == 0 && planet_had(p)) {
            *on = 1;
        }
    }
}

/* Three level starts take the hero from where the ship lands when an item given there is owned:
 *   - Maktar Nebula's hint controller (func_L02_00409D78) puts him by the bridges' Electrolyzer
 *     puzzle in the level's first three frames, the puzzle not done.
 *   - Joba's spot by the arena's way out (class 4478, its first update) puts him at the Infiltrator
 *     lock's gate (363.18, 680.68, 155.73), its spot not done: in the game the Cage Match's
 *     Infiltrator leaves him there.
 *   - Tabora's progress controller (tabora_progress_update, class 3114, its first update) puts him
 *     at the Canyon Glide's start with the Glider owned, its spot not done (one of Tabora's four
 *     g_level_progress_flags): in the game the Underground Mines' Glider leaves him there.
 * Had from another place, the item took the player from his ship at every landing. So while the
 * level loads, and for LANDING_HIDE_TICKS of play after, the item shows not owned; then it is the
 * player's again (with any he got meanwhile). */
#define LANDING_HIDE_TICKS 30
static int s_landing_from = -1;
static uint32_t s_landing_loads = ~0u;
static int s_landing_ticks;

static int landing_item(int level) {
    return level == R2_MAKTAR   ? R2_ELECTROLYZER
           : level == R2_JOBA   ? R2_INFILTRATOR
           : level == R2_TABORA ? R2_GLIDER
                                : -1;
}

static void landing_release(void) {
    if (!s_landing_hidden) {
        return;
    }

    s_landing_hidden = 0;

    if (s_landing_real > *owned(s_landing_item)) {
        *owned(s_landing_item) = s_landing_real;
    }
}

static void landing_hide(const openrac_play_status* st) {
    const int from = s_landing_from;
    s_landing_from = st->level;
    const int item = landing_item(st->level);

    if (!rando_on() || item < 0) {
        landing_release();
        return;
    }

    if (s_landing_hidden && s_landing_item != item) {
        landing_release();
    }

    if (!s_landing_hidden && (from != st->level || st->loads != s_landing_loads)) {
        s_landing_item = item;
        s_landing_real = *owned(item);
        s_landing_ticks = 0;

        if (s_landing_real) {
            s_landing_hidden = 1;
            *owned(item) = 0;
            char line[160];
            snprintf(
                line,
                sizeof line,
                "item randomizer: %s's landing: the %s hidden from the level's start",
                st->level == R2_MAKTAR ? "Maktar"
                : st->level == R2_JOBA ? "Joba"
                                       : "Tabora",
                item == R2_ELECTROLYZER  ? "Electrolyzer"
                : item == R2_INFILTRATOR ? "Infiltrator"
                                         : "Glider"
            );
            log_line(OPENRAC_LOG_INFO, line);
        }
    }

    s_landing_loads = st->loads;

    if (s_landing_hidden && st->phase == OPENRAC_PLAY_PLAYING
        && ++s_landing_ticks >= LANDING_HIDE_TICKS) {
        landing_release();
    }
}

/* Two spots put the hero there, at the level's start, when an item given there is owned and the
 * story's byte for the spot (progress + its offset) is not set; the game sets it once the hero walks
 * to the spot:
 *   - Barlow's by the inventor (its first update, in the level's first five ticks), the Thermanator
 *     (g_map_event_flag_a, +0x12);
 *   - Oozla's by the Tractor Beam's seller (a controller's first update), the Tractor Beam (+0x9B).
 * Had from another place, the item took the player from his ship at every landing. So with it owned,
 * the byte is set: he lands by his ship, as once he has been to the spot. (Its ownership is not
 * hidden as Maktar's and Joba's are: Barlow's elevator reads the Thermanator's from the level's
 * second tick, and rises with it owned.) */
static const struct {
    int item;
    uint32_t done;
} k_spot_landings[] = {
    {R2_THERMANATOR, 0x12u},
    {R2_TRACTOR_BEAM, 0x9Bu},
};

static void spot_landings(void) {
    for (size_t k = 0; rando_on() && k < sizeof k_spot_landings / sizeof k_spot_landings[0]; ++k) {
        uint8_t* done = byte_at(s_disc->progress + k_spot_landings[k].done);

        if (real_owned(k_spot_landings[k].item) && *done == 0) {
            *done = 1;
        }
    }
}

static void coords_hold(int level) {
    for (int p = 0; p < 32; ++p) {
        const int i = s_coord_of[p];

        if (i < 0) {
            continue;
        }

        uint8_t* on = byte_at(s_disc->map + (uint32_t)p);

        if (scene_on(i, level) && !had(i)) {
            *on = 0;
        } else if (*on == 0 && planet_had(p)) {
            *on = 1;
        }
    }
}

/* Dobbo's Facility Terminal (UpdateDobboPaidOfferNpc, class 3600) is no reward trigger: at its first
 * update, as the level loads, it is done (state 9: its sale, the robot and the glide pad after it
 * skipped) when Hrugis Cloud's byte of the map is on. Its room is reached only by the teleporter by
 * the ship (it lands the hero at (316, 586, 394), the terminal at (315.6, 595.2, 393.9)). So, the
 * terminal's place not had, Hrugis Cloud is off the map only while the hero is in that room: the
 * teleporter taken, the byte is off and a terminal done is put back to state 0, to start its sale
 * now; out of the room (the teleporter back, the Ship Shack's shortcut, another level), Hrugis Cloud
 * had, the byte is on again. */
static const bn_disc* s_boldan_disc;
#define TERMINAL_CLASS 3600
#define TERMINAL_ROOM 40.0f /* the room: this far from the terminal */
static int s_terminal_room;

static int in_terminal_room(void) {
    uint32_t first = 0, count = 0;

    if (s_boldan_disc == NULL || s_api->hero_pose == NULL
        || !bn_mobys(
            s_api->memory, s_api->relocate_data(s_boldan_disc->moby_table), &first, &count
        )) {
        return 0;
    }

    openrac_pose pose;
    memset(&pose, 0, sizeof pose);
    pose.size = sizeof pose;

    if (s_api->hero_pose(&pose) != OPENRAC_HOOK_OK) {
        return 0;
    }

    for (uint32_t k = 0; k < count; ++k) {
        const uint32_t moby = first + k * BN_MOBY_SIZE;
        int16_t oclass;
        memcpy(&oclass, byte_at(moby + 0xAAu), 2);
        uint8_t* state = byte_at(moby + 0x20u);

        if (oclass != TERMINAL_CLASS || *state >= 0x7Fu) {
            continue;
        }

        float at[3];
        memcpy(at, byte_at(moby + 0x10u), sizeof at);
        const float dx = at[0] - pose.position[0], dy = at[1] - pose.position[1],
                    dz = at[2] - pose.position[2];

        if (dx * dx + dy * dy + dz * dz > TERMINAL_ROOM * TERMINAL_ROOM) {
            return 0;
        }

        if (*state == 9u) {
            *state = 0;
            log_line(
                OPENRAC_LOG_INFO,
                "item randomizer: Dobbo's Facility Terminal, its place not had: its sale started "
                "again"
            );
        }

        return 1;
    }

    return 0;
}

static void terminal_hold(int level) {
    const int i = s_coord_of[R2_HRUGIS];

    if (i < 0) {
        return;
    }

    uint8_t* on = byte_at(s_disc->map + (uint32_t)R2_HRUGIS);
    const int room = scene_on(i, level) && !had(i) && in_terminal_room();

    if (room) {
        *on = 0;
    } else if (*on == 0 && planet_had(R2_HRUGIS)) {
        *on = 1;
    }

    if (room != s_terminal_room) {
        s_terminal_room = room;
        log_line(
            OPENRAC_LOG_INFO,
            room ? "item randomizer: in Dobbo's Facility Terminal's room: Hrugis Cloud off the map"
                 : "item randomizer: out of Dobbo's Facility Terminal's room"
        );
    }
}

/* Maktar's Photo Booth (message_sequence_update, class 3153) is no reward trigger: each tick it
 * waits for the hero in its booth, and plays its scene (then unlocks Endako: the place Maktar: Photo
 * Booth) only while Endako's byte of the map is off and its story byte (progress + 4) is not set. So,
 * its place not had, Endako is off the map only while the hero is by the booth (BOOTH_NEAR of its
 * controller): the ship's map is the player's anywhere else on Maktar. */
#define BOOTH_CLASS 3153
#define BOOTH_NEAR 40.0f

static int by_booth(void) {
    uint32_t first = 0, count = 0;

    if (s_boldan_disc == NULL || s_api->hero_pose == NULL
        || !bn_mobys(
            s_api->memory, s_api->relocate_data(s_boldan_disc->moby_table), &first, &count
        )) {
        return 0;
    }

    openrac_pose pose;
    memset(&pose, 0, sizeof pose);
    pose.size = sizeof pose;

    if (s_api->hero_pose(&pose) != OPENRAC_HOOK_OK) {
        return 0;
    }

    for (uint32_t k = 0; k < count; ++k) {
        const uint32_t moby = first + k * BN_MOBY_SIZE;
        int16_t oclass;
        memcpy(&oclass, byte_at(moby + 0xAAu), 2);

        if (oclass != BOOTH_CLASS || *byte_at(moby + 0x20u) >= 0x7Fu) {
            continue;
        }

        float at[3];
        memcpy(at, byte_at(moby + 0x10u), sizeof at);
        const float dx = at[0] - pose.position[0], dy = at[1] - pose.position[1],
                    dz = at[2] - pose.position[2];
        return dx * dx + dy * dy + dz * dz <= BOOTH_NEAR * BOOTH_NEAR;
    }

    return 0;
}

static void booth_hold(int level) {
    const int i = s_coord_of[R2_ENDAKO];

    if (i < 0) {
        return;
    }

    uint8_t* on = byte_at(s_disc->map + (uint32_t)R2_ENDAKO);
    const int near = scene_on(i, level) && !had(i) && by_booth();

    if (near) {
        *on = 0;
    } else if (*on == 0 && planet_had(R2_ENDAKO)) {
        *on = 1;
    }
}

/* Four scenes are their level's own copy of the reward trigger (requirement_trigger_update, class
 * 3950), which the reward trigger's hook point does not see: Todano's Rocket Silo (the place Todano:
 * Search Rocket Silo, Boldan's coordinates), Oozla's at the Megacorp store's end (the place Oozla:
 * End of Store Cutscene, Maktar Nebula's, func_L01_00410AD0), Boldan's at Fizzwidget, the path's
 * end (the place Boldan: Find Fizzwidget, Aranos Prison's, func_L13_0041CD20) and, as far as play
 * shows, Barlow's after the first hoverbike race (Feltzin's; race_tick too). At its first update,
 * as the level loads, each deletes itself when its planet is on the map. So, its place not had, its
 * planet is off the map while its level loads and for LANDING_HIDE_TICKS of play after; then the
 * ship's map is the player's. */
static const int k_silo_planets[] = {R2_BOLDAN, R2_MAKTAR, R2_ARANOS_PRISON, R2_FELTZIN};
#define SILO_COUNT (sizeof k_silo_planets / sizeof k_silo_planets[0])
static int s_silo_from = -1, s_silo_ticks[SILO_COUNT];
static uint32_t s_silo_loads = ~0u;

static void silo_hold(const openrac_play_status* st) {
    const int from = s_silo_from;
    s_silo_from = st->level;

    for (size_t k = 0; k < SILO_COUNT; ++k) {
        const int planet = k_silo_planets[k];
        const int i = s_coord_of[planet];

        if (i < 0) {
            continue;
        }

        int held = 0;

        if (scene_on(i, st->level) && !had(i)) {
            if (from != st->level || st->loads != s_silo_loads) {
                s_silo_ticks[k] = 0;
            }

            held = s_silo_ticks[k] < LANDING_HIDE_TICKS;

            if (st->phase == OPENRAC_PLAY_PLAYING) {
                ++s_silo_ticks[k];
            }
        }

        uint8_t* on = byte_at(s_disc->map + (uint32_t)planet);

        if (held) {
            *on = 0;
        } else if (*on == 0 && planet_had(planet)) {
            *on = 1;
        }
    }

    s_silo_loads = st->loads;
}

/* Levels that turn their scene off by a planet's byte, not by a reward trigger the mod's
 * trigger_hook sees: while the player is on the level, its place not had, the planet is off the
 * map's bytes; anywhere else, the planet had, it is on again. The map's list (the menu) keeps it.
 *   - The Jamming Array (level 26, Maktar Nebula's challenge): its towers destroyed, the scene that
 *     ends it and puts Barlow on the map (Maktar: Deactivate Jamming Array) did not play when Barlow
 *     was on the map already, given by another place.
 *   - Siberius: with Tabora on the map, the level is as after the Thief (func_L07_003F7BF0,
 *     func_L07_003FF618, func_L07_0040E198 read Tabora's byte), and the truck's back door to the
 *     Thief (Siberius: Defeat Thief) is shut. */
static const struct {
    int planet, level;
} k_level_holds[] = {
    {R2_BARLOW, R2_JAMMING_ARRAY},
    {R2_TABORA, R2_SIBERIUS},
};

static void level_hold(int level) {
    for (size_t k = 0; k < sizeof k_level_holds / sizeof k_level_holds[0]; ++k) {
        const int planet = k_level_holds[k].planet;
        const int i = s_coord_of[planet];

        if (i < 0) {
            continue;
        }

        uint8_t* on = byte_at(s_disc->map + (uint32_t)planet);
        const int held = level == k_level_holds[k].level && !had(i);

        if (held) {
            *on = 0;
        } else if (*on == 0 && planet_had(planet)) {
            *on = 1;
        }
    }
}

/* The ship's map's list (r2_disc.map_order): the game's MarkLevelAvailable appends a planet only
 * when its byte is off, so a planet whose byte the mod turned on (coords_hold, trigger_hook) before
 * its unlock ran was never listed, and one whose byte it turned off while listed was listed twice.
 * Each tick the list is mended: a planet listed twice keeps its first place, and a planet the
 * player has whose byte is on is listed. The game lists only levels below 0x15 and the Ship Shack;
 * Aranos (0) is the list's empty entry. */
#define MAP_ORDER_COUNT 28

static int map_listed(int planet) {
    return planet > 0 && (planet < 0x15 || planet == R2_SHIP_SHACK);
}

static void map_mend(void) {
    int32_t list[MAP_ORDER_COUNT], kept[MAP_ORDER_COUNT];
    uint32_t seen = 0;
    int count = 0, changed = 0;

    for (int k = 0; k < MAP_ORDER_COUNT; ++k) {
        list[k] = (int32_t)get32(s_disc->map_order + (uint32_t)k * 4u);
        kept[k] = 0;
    }

    for (int k = 0; k < MAP_ORDER_COUNT; ++k) {
        const int32_t p = list[k];

        if (p == 0) {
            continue;
        }

        if (p > 0 && p < 32 && ((seen >> p) & 1u)) {
            changed = 1; /* a second place: dropped */
            continue;
        }

        if (p > 0 && p < 32) {
            seen |= 1u << p;
        }

        kept[count++] = p;
    }

    for (int p = 1; p < 32 && count < MAP_ORDER_COUNT; ++p) {
        if (map_listed(p) && !((seen >> p) & 1u) && *byte_at(s_disc->map + (uint32_t)p) != 0
            && planet_had(p)) {
            kept[count++] = p;
            seen |= 1u << p;
            changed = 1;
        }
    }

    for (int k = 0; changed && k < MAP_ORDER_COUNT; ++k) {
        set32(s_disc->map_order + (uint32_t)k * 4u, (uint32_t)kept[k]);
    }
}

static void shack_start_tick(const openrac_play_status* st) {
    const int from = s_shack_from;
    s_shack_from = st->level;

    if (!s_shack_start || st->phase != OPENRAC_PLAY_PLAYING || st->level == R2_SHIP_SHACK
        || st->loads == s_shack_sent) {
        return;
    }

    const int tutorial = st->level == R2_ARANOS;

    if (!tutorial && from != R2_ARANOS) {
        return;
    }

    if (tutorial) {
        start_give();

        for (int planet = 0; planet < 32; ++planet) {
            if (s_plan.start_planets & R2_PLANET(planet)) {
                s_giving = 1;
                s_unlock(planet);
                s_giving = 0;
            }
        }
    }

    if (s_api->play_travel(s_mod, R2_SHIP_SHACK) == OPENRAC_HOOK_OK) {
        s_shack_sent = st->loads;
        log_line(
            OPENRAC_LOG_INFO,
            tutorial ? "item randomizer: the tutorial skipped, to Slim "
                       "Cognito's Ship Shack"
                     : "item randomizer: after the tutorial, to Slim "
                       "Cognito's Ship Shack"
        );
    }
}

/* ---- the Hypnomatic Parts ----
 *
 * The game's three part bytes are what the gadgets menu ("Hypnomatic: 1/3 Parts") and the Hypnotist
 * read: they show the parts the player has had as rewards, the first ones on. A part's place had is
 * a bit of the mod save data (R2V3). On a part's level, while its place is not had, its byte is off,
 * so its pickup is there; the byte turned on there (the pickup picked up) is that place had. */

/* The parts' places had by the part bytes, as slot bits: the bytes were those places had before R2V3. */
static uint64_t parts_from_bytes(void) {
    uint64_t bits = 0;

    for (int k = 0; k < R2_PART_COUNT; ++k) {
        const int i = s_part_of[k];

        if (i >= 0 && s_slot_bit[i] >= 0 && *byte_at(s_disc->parts + k_part_at[k]) != 0) {
            bits |= (uint64_t)1 << s_slot_bit[i];
        }
    }

    return bits;
}

static uint32_t s_parts_loads = 0xFFFFFFFFu;
static int s_parts_level = -1, s_parts_playing;

static void parts_tick(const openrac_play_status* st) {
    if (!rando_on()) {
        s_parts_level = -1;
        return;
    }

    const uint64_t bits = slots(); /* a load's data read again first */

    if (!s_slots_parts) {
        slots_write(bits); /* R2V3, with the parts' places from the bytes as they are */
    }

    const int playing = st->phase == OPENRAC_PLAY_PLAYING || st->phase == OPENRAC_PLAY_SCENE;
    const int same =
        playing && s_parts_playing && st->loads == s_parts_loads && st->level == s_parts_level;
    s_parts_loads = st->loads;
    s_parts_level = st->level;
    s_parts_playing = playing;

    for (int k = 0; k < R2_PART_COUNT; ++k) {
        const int i = s_part_of[k];

        if (same && i >= 0 && r2_locations[i].level == st->level && !had(i)
            && *byte_at(s_disc->parts + k_part_at[k]) != 0) {
            mark_had(i); /* picked up: records_tick gives its reward */
        }
    }

    const int n = rewards_had(R2R_PART);

    for (int k = 0; k < R2_PART_COUNT; ++k) {
        const int i = s_part_of[k];

        if (i < 0) {
            continue;
        }

        const int held = r2_locations[i].level == st->level && !had(i);
        *byte_at(s_disc->parts + k_part_at[k]) = (uint8_t)(!held && k < n);
    }
}

/* ---- the story's trips ----
 *
 * The Thief beaten on Siberius, the game flies the hero to Tabora; Fizzwidget found on Boldan, to
 * Aranos Prison. With Shuffle coordinates the hero is flown on to the Ship Shack from there, whether
 * or not the player has that planet's coordinates: the place gives its own reward, not the trip
 * (and a planet the player has not stays off his map: its own load passes only for a planet he
 * has, unlock_hook). Aranos Prison's cell takes Clank's packs as it loads; cell_tick gives the
 * player's back as he leaves. */
static const struct {
    int from, to;
    const char* line;
} k_trips[] = {
    {R2_SIBERIUS,
     R2_TABORA,
     "item randomizer: the Thief's trip to Tabora, on to Slim Cognito's Ship Shack"},
    {R2_BOLDAN,
     R2_ARANOS_PRISON,
     "item randomizer: Fizzwidget's trip to Aranos Prison, on to Slim Cognito's Ship Shack"},
};

static int s_trip_from = -1;               /* the level of the last tick in play */
static uint32_t s_trip_sent = 0xFFFFFFFFu; /* the load the travel was asked at */

static void trip_tick(const openrac_play_status* st) {
    if (st->phase != OPENRAC_PLAY_PLAYING) {
        return; /* a scene's ticks (the landing) are not the level before */
    }

    const int from = s_trip_from;
    s_trip_from = st->level;

    if (!(s_plan.settings.rac2 & R2O_COORDS) || st->loads == s_trip_sent
        || s_api->play_travel == NULL) {
        return;
    }

    for (size_t k = 0; k < sizeof k_trips / sizeof k_trips[0]; ++k) {
        if (st->level == k_trips[k].to && from == k_trips[k].from
            && s_api->play_travel(s_mod, R2_SHIP_SHACK) == OPENRAC_HOOK_OK) {
            s_trip_sent = st->loads;
            log_line(OPENRAC_LOG_INFO, k_trips[k].line);
        }
    }
}

/* ---- Aranos Prison's cell ----
 *
 * The prison's lift scene (lift_scene_update, its first update) takes Clank's packs: the
 * Heli-Pack's and the Thruster-Pack's owned and new bytes 0 with the cell not escaped, both 1 at
 * its end or with it escaped before (owned or not). Left another way (the Ship Shack's buttons,
 * the trip on), the packs stayed taken, and a pack the game gave (an unshuffled place's) was gone.
 * So each pack is as it was on the level before the prison once the player is out of it; a pack
 * from a place had there is given again with the rest at the level's start. */
static const int k_cell_packs[2] = {R2_HELI_PACK, R2_THRUSTER_PACK};
static uint8_t s_cell_kept[2][2]; /* each pack's owned and new bytes, out of the prison */
static int s_cell_in;             /* in the prison, its packs kept */

static void cell_tick(const openrac_play_status* st) {
    if (st->phase == OPENRAC_PLAY_FRONT_END || !rando_on()) {
        s_cell_in = 0; /* a game loaded is its own packs */
        return;
    }

    if (st->phase != OPENRAC_PLAY_PLAYING && st->phase != OPENRAC_PLAY_SCENE) {
        return;
    }

    if (st->level == R2_ARANOS_PRISON) {
        s_cell_in = 1;
        return;
    }

    for (int k = 0; k < 2; ++k) {
        uint8_t* own = owned(k_cell_packs[k]);
        uint8_t* fresh = byte_at(NEW_FLAG + (uint32_t)k_cell_packs[k]);

        if (s_cell_in) {
            *own = s_cell_kept[k][0];
            *fresh = s_cell_kept[k][1];
        }

        s_cell_kept[k][0] = *own;
        s_cell_kept[k][1] = *fresh;
    }

    s_cell_in = 0;
}

/* ---- Skip Clank sections (the setting skip_clank_sections) ----
 *
 * The hero as Clank (his states 63 to 95; 97 is a scene's) on Endako or Aranos Prison, playing, is
 * put where his section ends, by g_hero_position (the hero's +0x80: 0x189EA0 on NTSC-U; the hero is
 * clank_off - 0x24FC on each disc), for 3 ticks, once each time he becomes Clank; the game's own end
 * does the rest. Endako's (after Clank's rescue) ends on the button past the two-bot door, its scene
 * giving Ratchet back (the story's byte +0x08, 0x1395C0, then on: no skip). Aranos Prison's first
 * (the cell) ends on the swap pad by the lift (+0x29, 0x1395E1, then on); its second (from that pad)
 * on the pad at its far end. */
#define CLANK_TICKS 3

static int s_skip_clank;
static int s_clank_ticks;
static int s_clank_level = -1;

static void clank_skip(const openrac_play_status* st) {
    if (!s_skip_clank || s_disc == NULL || s_api->hero_pose == NULL
        || (st->level != R2_ENDAKO && st->level != R2_ARANOS_PRISON)) {
        s_clank_ticks = 0;
        return;
    }

    if (st->level != s_clank_level) {
        s_clank_level = st->level;
        s_clank_ticks = 0;
    }

    openrac_pose pose;
    memset(&pose, 0, sizeof pose);
    pose.size = sizeof pose;

    if (s_api->hero_pose(&pose) != OPENRAC_HOOK_OK) {
        return;
    }

    if (pose.state < 63 || pose.state > 95) {
        if (pose.state != 97) {
            s_clank_ticks = 0;
        }
        return;
    }

    if (s_clank_ticks >= CLANK_TICKS || st->phase != OPENRAC_PLAY_PLAYING) {
        return;
    }

    static const float k_endako[3] = {212.3f, 318.0f, 134.1f};
    static const float k_cell[3] = {344.7f, 202.4f, 119.2f};
    static const float k_far[3] = {344.8f, 296.4f, 143.3f};
    const float* to;

    if (st->level == R2_ENDAKO) {
        if (*byte_at(s_disc->progress + 0x08u) != 0) {
            return;
        }
        to = k_endako;
    } else {
        to = *byte_at(s_disc->progress + 0x29u) == 0 ? k_cell : k_far;
    }

    memcpy(byte_at(s_disc->clank_off - 0x24FCu + 0x80u), to, 3 * sizeof(float));
    ++s_clank_ticks;
}

/* ---- Endako: no way on, on the teleporter ----
 *
 * Clank's apartment gives the Swingshot's place (Moby_SwingshotArea_Update), and the way back to the
 * ship is the Swingshot's course to its teleporter. A player without the Swingshot once that place is
 * newly had here (this visit, playing), out of the scene for 30 ticks, is put on the course's end
 * pad (class 2437, at 356.66, 184.89, 162.76), by g_hero_position for 3 ticks; Triangle there takes
 * him to the ship as the course's end would. With the Swingshot, the course is the game's.
 *
 * Clank's part (the story's byte +0x08 as Ratchet is back) is the same with the Heli-Pack and the
 * Thruster-Pack: the way on is over the cranes to Slim Cognito's ship and the teleporter by it (class
 * 2437, at 295.79, 485.20, 135.46). A player with neither pack is put on that one; its Triangle opens
 * the one by the ship too, as the game has it. */
#define APARTMENT_WAIT 30

static int s_apartment_had = -1; /* the place's had at the last tick, -1 a new visit */
static int s_apartment_ticks = -1;
static uint32_t s_apartment_loads = 0xFFFFFFFFu;
static const float k_apartment_pad[3] = {356.66f, 184.89f, 163.2f};
static int s_clank_end_done = -1; /* Clank's part done at the last tick, -1 a new visit */
static int s_clank_end_ticks = -1;
static uint32_t s_clank_end_loads = 0xFFFFFFFFu;
static const float k_clank_end_pad[3] = {295.79f, 485.2f, 135.9f};

/* The hero onto a pad: *ticks from 0 (-1 none), counted once he is Ratchet and playing; at
 * APARTMENT_WAIT, with item a or b (0 none) owned he stays, else he is put there for CLANK_TICKS. */
static void pad_tick(
    const openrac_play_status* st, int* ticks, int a, int b, const float pad[3], const char* line
) {
    if (*ticks < 0) {
        return;
    }

    openrac_pose pose;
    memset(&pose, 0, sizeof pose);
    pose.size = sizeof pose;

    if (s_api->hero_pose(&pose) != OPENRAC_HOOK_OK) {
        return;
    }

    if (st->phase != OPENRAC_PLAY_PLAYING || pose.state == 97 || (pose.state >= 63 && pose.state <= 95)) {
        if (*ticks < APARTMENT_WAIT) {
            *ticks = 0;
        }
        return;
    }

    if (*ticks < APARTMENT_WAIT) {
        ++*ticks;
        return;
    }

    if (*ticks == APARTMENT_WAIT) {
        if (real_owned(a) || (b != 0 && real_owned(b))) {
            *ticks = -1;
            return;
        }
        log_line(OPENRAC_LOG_INFO, line);
    }

    memcpy(byte_at(s_disc->clank_off - 0x24FCu + 0x80u), pad, 3 * sizeof(float));

    if (++*ticks >= APARTMENT_WAIT + CLANK_TICKS) {
        *ticks = -1;
    }
}

static void clank_end_tick(const openrac_play_status* st) {
    if (st->loads != s_clank_end_loads || !rando_on() || s_disc == NULL || s_api->hero_pose == NULL
        || st->level != R2_ENDAKO) {
        s_clank_end_loads = st->loads; /* a new visit: done already is not this one's */
        s_clank_end_done = -1;
        s_clank_end_ticks = -1;
    }

    if (!rando_on() || s_disc == NULL || s_api->hero_pose == NULL || st->level != R2_ENDAKO
        || (st->phase != OPENRAC_PLAY_PLAYING && st->phase != OPENRAC_PLAY_SCENE)) {
        return;
    }

    const int done = *byte_at(s_disc->progress + 0x08u) != 0;

    if (s_clank_end_done == 0 && done) {
        s_clank_end_ticks = 0;
    }

    s_clank_end_done = done;
    pad_tick(
        st,
        &s_clank_end_ticks,
        R2_HELI_PACK,
        R2_THRUSTER_PACK,
        k_clank_end_pad,
        "item randomizer: Clank's part of Endako done with neither pack: on the teleporter by Slim Cognito"
    );
}

static void apartment_tick(const openrac_play_status* st) {
    const int i = s_location_of[R2_SWINGSHOT];

    if (st->loads != s_apartment_loads) { /* a new visit: what is had already is not this one's */
        s_apartment_loads = st->loads;
        s_apartment_had = -1;
        s_apartment_ticks = -1;
    }

    if (!rando_on() || s_disc == NULL || s_api->hero_pose == NULL || i < 0 || st->level != R2_ENDAKO) {
        s_apartment_had = -1;
        s_apartment_ticks = -1;
        return;
    }

    const int now = had(i);

    if (s_apartment_had == 0 && now) {
        s_apartment_ticks = 0;
    }

    s_apartment_had = now;
    pad_tick(
        st,
        &s_apartment_ticks,
        R2_SWINGSHOT,
        0,
        k_apartment_pad,
        "item randomizer: Endako's apartment done with no Swingshot: on the teleporter"
    );
}

/* ---- Boldan's Nanotech at any hour (the setting boldan_nanotech_any_hour) ----
 *
 * The boldan-nanotech mod's (boldan.h): Boldan's clock tower shows the Nanotech Boost by it only on
 * an even hour of the console's clock, and hides it on an odd one. On, the boost is shown again, as
 * the clock shows it on an even hour, right after the clock's update (the hook point
 * rac2.moby.boldan_clock.update, an OpenRAC with it), and each tick on Boldan. */
static int s_boldan;
static const bn_disc* s_boldan_disc;
static void (*s_boldan_clock)(uint32_t);

static void boldan_show(void) {
    if (!s_boldan || s_boldan_disc == NULL || s_level != BN_LEVEL_BOLDAN) {
        return;
    }

    uint32_t first = 0, count = 0;

    if (!bn_mobys(s_api->memory, s_api->relocate_data(s_boldan_disc->moby_table), &first, &count)) {
        return;
    }

    const int index = bn_find_clock(s_api->memory, first, count);
    const uint32_t clock = index >= 0 ? first + (uint32_t)index * BN_MOBY_SIZE : 0;

    if (clock != 0 && bn_hour_hides(s_api->memory, clock)) {
        const uint32_t upgrade = bn_upgrade_of(s_api->memory, first, count, clock);

        if (upgrade != 0) {
            bn_show(s_api->memory, upgrade);
        }
    }
}

static void boldan_clock_hook(uint32_t clock) {
    s_boldan_clock(clock);
    boldan_show();
}

/* ---- A platinum bolt that gives something else: no pickup scene ----
 *
 * A platinum bolt (platinum_bolt_update, class 0x46E, each level's own copy) touched plays its pickup
 * scene (teleporter_start_arrival: a fade, the hero facing it with his animation 0x7B, the camera
 * held) unless the short at +0xC of its vars is set: then it is had at once, as the hero touches it
 * (its sound, its "You got", the count on the screen). So, a platinum bolt whose place gives no
 * platinum bolt has it set, and the reward is had with no scene. Its place: the bolt's index (the
 * first word of its vars) plus the level's times four, as the game keeps its byte. */
#define PLATINUM_CLASS 0x46E
#define PLATINUM_QUICK 0xCu /* s16 of its vars: set, no pickup scene */

static int platinum_place(int level, int32_t index) {
    if (index < 0 || index >= 4) {
        return -1;
    }
    const int key = level * 4 + (int)index;
    for (size_t i = 0; i < r2_location_count; ++i) {
        if (r2_locations[i].kind == R2K_PLATINUM && r2_locations[i].key == key) {
            return (int)i;
        }
    }
    return -1;
}

static void platinum_quick(int level) {
    uint32_t first = 0, count = 0;
    if (s_boldan_disc == NULL
        || !bn_mobys(s_api->memory, s_api->relocate_data(s_boldan_disc->moby_table), &first, &count)) {
        return;
    }
    for (uint32_t k = 0; k < count; ++k) {
        const uint32_t moby = first + k * BN_MOBY_SIZE;
        if (bn_class(s_api->memory, moby) != PLATINUM_CLASS || s_api->memory[moby + 0x20u] >= 0x7Fu) {
            continue;
        }
        const uint32_t vars = bn_u32(s_api->memory, moby + 0x68u);
        if (vars == 0 || vars > BN_RAM - 0x10u) {
            continue;
        }
        const int i = platinum_place(level, (int32_t)bn_u32(s_api->memory, vars));
        if (i < 0 || !s_plan.shuffled[i] || s_plan.reward[i].kind == R2R_PLATINUM || had(i)) {
            continue;
        }
        bn_put_u16(s_api->memory, vars + PLATINUM_QUICK, 1);
    }
}

/* ---- each tick ---- */

static void endako_sets(void) {
    static const int items[] = {R2_GRINDBOOTS, R2_HELI_PACK, R2_THRUSTER_PACK, R2_HYDRO_PACK};

    for (size_t k = 0; k < sizeof items / sizeof items[0]; ++k) {
        const int item = items[k];
        const int i = s_location_of[item];

        if (i < 0 || r2_locations[i].kind != R2K_DIRECT || *owned(item) == 0 || reward_had(item)) {
            continue;
        }

        if ((item == R2_HELI_PACK || item == R2_THRUSTER_PACK)
            && orig_Moby_EndakoRescue_Update != NULL) {
            continue; /* the rescue's own update says (hook_endako_rescue) */
        }

        *owned(item) = 0;
        *byte_at(NEW_FLAG + (uint32_t)item) = 0;

        if (!had(i)) {
            check(i);
        }
    }
}

/* Platinum bolts, challenges, races, arenas, boosts and parts: a record that turns on is that place had now. At a load the
 * records are taken as they are (a save loaded is not a pickup). */
static void records_tick(uint32_t loads) {
    const int fresh = loads != s_known_loads;
    s_known_loads = loads;

    for (size_t i = 0; i < r2_location_count; ++i) {
        const int kind = r2_locations[i].kind;

        if (!s_plan.shuffled[i]
            || (kind != R2K_PLATINUM && kind != R2K_CHALLENGE && kind != R2K_RACE
                && kind != R2K_ARENA && kind != R2K_NANOTECH && kind != R2K_PART)) {
            continue;
        }

        const int now = had((int)i);

        if (now && !s_known[i] && !fresh) {
            give_reward(s_plan.reward[i]);
            tell((int)i);

            if (kind == R2K_PLATINUM || kind == R2K_NANOTECH) {
                s_got_last[kind == R2K_NANOTECH] = (int)i; /* its "You got a Platinum Bolt!" */
            }
        }

        s_known[i] = (uint8_t)now;
    }
}

/* Barlow's first hoverbike race won (its win count, the story's +0x4D) is its Transmission's place
 * had, as the other races' are: the scene after it, which puts Feltzin on the map, did not play with
 * Feltzin on the map already, and the race gave nothing. A save with the race won has it too. */
static void race_tick(void) {
    const int i = s_coord_of[R2_FELTZIN];

    if (i >= 0 && live((size_t)i) && !had(i) && *byte_at(PROGRESS + 0x4Du) != 0) {
        check(i);
    }
}

/* A new game's starting weapons, once (MARK_START); the tutorial weapons the player did not
 * start with are not his. */
/* The tutorial's weapons owned that are not the player's are taken back (a give that went past the
 * hook, before the game was known to be the seed's, or the game's own bytes set). */
#define OMNIWRENCH 10 /* the wrench: always owned, its model always loaded */

static void tutorial_drop(void) {
    for (int k = 0; k < 2; ++k) {
        const int tutorial = k == 0 ? R2_LANCER : R2_GRAVITY_BOMB;

        if (!tutorial_not_ours(tutorial)) {
            continue;
        }

        if (*owned(tutorial) != 0) {
            *owned(tutorial) = 0;
            *byte_at(NEW_FLAG + (uint32_t)tutorial) = 0;
        }

        // The quick select's eight slots (i32, after the weapon in hand) keep it no longer.
        for (uint32_t slot = 0; slot < QUICK_SLOTS; ++slot) {
            if (get32(QUICK + slot * 4u) == (uint32_t)tutorial) {
                set32(QUICK + slot * 4u, 0);
            }
        }

        // In his hand (a new game puts the Lancer there, and a save keeps it): the wrench instead.
        // A level loads the models of the weapons owned only, so drawing an unowned one held reads
        // model data that is not there (the port stops: "WAD buffer lies outside game RAM"). Not a
        // switch request (the game carries those out later, and many at once crash it too).
        if (get32(s_disc->equipped) == (uint32_t)tutorial) {
            set32(s_disc->equipped, OMNIWRENCH);
        }
    }
}

/* A save loaded or a game started (on_save_data): its data, and what it has is not new. */
static void save_loaded(void* user) {
    s_order_fresh = 1;
    slots_read(user);
}

/* The places had since the last look, after the others in s_order (the Item Log's order). What a
 * game has as it is loaded or started is not new: it is only seen (save_loaded). A load's tick is
 * passed over: a save's comes before its on_save_data, a level's has what it had. */
static void order_tick(uint32_t loads) {
    (void)slots(); /* a load's data first */

    if (loads != s_order_loads) {
        s_order_loads = loads;
        return;
    }

    const size_t n = r2_location_count < ORDER_MAX ? r2_location_count : ORDER_MAX;
    int grew = 0;

    for (size_t i = 0; i < n; ++i) {
        const int now = live(i) && had((int)i);

        if (now && !s_order_seen[i] && !s_order_fresh) {
            int known = 0;

            for (uint32_t k = 0; k < s_order_count && !known; ++k) {
                known = s_order[k] == i;
            }

            if (!known && s_order_count < ORDER_MAX) {
                s_order[s_order_count++] = (uint16_t)i;
                grew = 1;
            }
        }

        s_order_seen[i] = (uint8_t)now;
    }

    s_order_fresh = 0;

    if (grew) {
        slots_write(slots());
    }
}

static void start_tick(void) {
    if ((get32(MARK_BITS) >> MARK_START) & 1u) {
        return;
    }

    mark_bits_set(MARK_START);
    tutorial_drop();
    start_give();

    if (r2_start_choice(&s_plan.settings) != R2_START_VANILLA) {
        char text[NOTICE_SIZE];
        snprintf(
            text,
            sizeof text,
            "starting with %s and %s",
            r2_item_name(s_plan.start[0]),
            r2_item_name(s_plan.start[1])
        );
        notice(text);
    }
}

static void each_tick(void* user) {
    (void)user;
    arena_tick();

    if (s_notice_ticks > 0 && --s_notice_ticks == 0) {
        s_api->play_notice(s_mod, NULL);
    }

    openrac_play_status st;
    memset(&st, 0, sizeof st);
    st.size = sizeof st;

    if (s_api->play_status(&st) != OPENRAC_HOOK_OK || st.level < 0) {
        return;
    }

    rm.enabled = s_reward_models && rando_on();
    s_level = st.level;
    s_tick_loads = st.loads;
    boldan_show();
    landing_hide(&st);
    spot_landings();

    // Each tick, a level loading too: before the level draws the hero, not after.
    if (rando_on() && ((get32(MARK_BITS) >> MARK_START) & 1u)) {
        tutorial_drop();
    }

    // Before the level's scenes first run: a place's scene plays though its planet is on the map.
    // (Only for an OpenRAC without the reward trigger's hook point: with it, trigger_hook.)
    if (s_trigger == NULL && rando_on() && (s_plan.settings.rac2 & R2O_COORDS)) {
        coords_hold(st.level);
    } else if (rando_on() && (s_plan.settings.rac2 & R2O_COORDS)) {
        terminal_hold(st.level);
        level_hold(st.level);
        booth_hold(st.level);
        silo_hold(&st);
    }

    if (rando_on() && (s_plan.settings.rac2 & R2O_COORDS)) {
        map_mend();
    }

    parts_tick(&st);
    shack_tick(&st);

    if (st.phase == OPENRAC_PLAY_PLAYING || st.phase == OPENRAC_PLAY_SCENE) {
        gate_tick();
    }

    if (rando_on()) {
        vendor_tick();
    }

    text_tick();
    cell_tick(&st);
    clank_skip(&st);
    apartment_tick(&st);
    clank_end_tick(&st);

    if (rando_on()) {
        item_puzzles();
    }

    if ((st.phase != OPENRAC_PLAY_PLAYING && st.phase != OPENRAC_PLAY_SCENE) || !rando_on()) {
        return;
    }

    records_tick(st.loads);
    race_tick();
    order_tick(st.loads);
    platinum_quick(st.level);

    // A pack had (the Heli-Pack or the Thruster-Pack, from anywhere): Clank on his back now. The game
    // sets him off as a level loads when he has none (before Endako), so a pack given mid-level
    // waited for the next load. Not in Aranos Prison, whose cell takes the packs away.
    if (st.level != R2_ARANOS_PRISON && (*owned(R2_HELI_PACK) || *owned(R2_THRUSTER_PACK))) {
        *byte_at(s_disc->clank_off) = 0;
    }

    tweaks_tick(&st);

    if (st.level == R2_ENDAKO) {
        endako_sets();
    }

    if (st.level == R2_JOBA) {
        joba_locks(&st);
    }

    if (st.phase == OPENRAC_PLAY_PLAYING && st.loads != s_loads) {
        s_loads = st.loads;
        start_tick();

        // Each level's start: every reward had is held, the starting weapons too.
        for (size_t i = 0; st.level != R2_ARANOS_PRISON && i < r2_location_count; ++i) {
            const r2_reward r = s_plan.reward[i];

            if (live(i) && r.kind == R2R_ITEM && r.value > 0 && had((int)i)
                && real_owned(r.value) == 0) {
                give_item(r.value);
            }
        }

        if (st.level != R2_ARANOS_PRISON) {
            start_give();
        }

        wrench_hold();
    }

    shack_start_tick(&st);
    trip_tick(&st);
}

/* ---- the placement, and a party's ---- */

static int play_settings(const rando_settings* settings) {
    rando_settings s = *settings;
    s.keep_start = 1;
    s.start_weapons = RANDO_START_WEAPONS_NONE; /* Ratchet & Clank's choice */
    s.gold_progression = 0; /* Ratchet & Clank's choice */

    if (r2_solve(&s, &s_plan) != 0) {
        return 0;
    }

    rando_encode(&s_plan.settings, s_code);

    for (int id = 0; id < R2_ITEM_COUNT; ++id) {
        s_location_of[id] = -1;
    }

    for (int p = 0; p < 32; ++p) {
        s_coord_of[p] = -1;
    }

    for (int k = 0; k < R2_WRENCH_COUNT; ++k) {
        s_wrench_of[k] = -1;
    }

    for (int k = 0; k < R2_PART_COUNT; ++k) {
        s_part_of[k] = -1;
    }

    s_got_last[0] = s_got_last[1] = -1;
    int marks = 0, slot_bits = 0;

    for (size_t i = 0; i < r2_location_count; ++i) {
        const r2_location* l = &r2_locations[i];
        const int by_item = l->kind == R2K_GIVE || l->kind == R2K_DIRECT;
        const int slot =
            l->kind == R2K_MEGACORP || l->kind == R2K_GADGETRON || l->kind == R2K_COORD;
        s_mark_bit[i] =
            (by_item || l->kind == R2K_WRENCH) && marks < (int)MARK_START ? marks++ : -1;

        if (l->kind == R2K_WRENCH && live(i) && l->key < R2_WRENCH_COUNT) {
            s_wrench_of[l->key] = (int)i;
        }

        s_slot_bit[i] = slot && slot_bits < 64 ? slot_bits++ : -1;

        if (l->kind == R2K_PART && live(i) && l->key < R2_PART_COUNT) {
            s_part_of[l->key] = (int)i;
        }

        if (l->kind == R2K_COORD && live(i) && l->key < 32) {
            s_coord_of[l->key] = (int)i;
        }

        s_known[i] = 0;

        if ((by_item || l->kind == R2K_MEGACORP || l->kind == R2K_GADGETRON) && live(i)
            && l->key < R2_ITEM_COUNT) {
            s_location_of[l->key] = (int)i;
        }
    }

    // The Hypnomatic Parts' places had: bits after every other place's (R2V3).
    for (size_t i = 0; i < r2_location_count; ++i) {
        if (r2_locations[i].kind == R2K_PART) {
            s_slot_bit[i] = slot_bits < 64 ? slot_bits++ : -1;
        }
    }

    s_known_loads = 0xFFFFFFFFu;
    return 1;
}

static void publish_rules(void) {
    char text[200];
    const unsigned r = s_plan.settings.rac2;
    snprintf(
        text,
        sizeof text,
        "Logic: %s%s%s%s%s%s%s%s%s%s",
        rando_difficulty_name(s_plan.settings.difficulty),
        (s_plan.settings.pools & POOL_GADGETS) ? "\nShuffles gadgets" : "",
        (s_plan.settings.pools & POOL_WEAPONS) ? "\nShuffles weapons" : "",
        (r & R2O_PLATINUM) ? "\nShuffles platinum bolts" : "",
        (r & R2O_MEGACORP) ? "\nRandomizes the Megacorp vendor" : "",
        (r & R2O_GADGETRON) ? "\nRandomizes the Gadgetron vendor" : "",
        (r & R2O_CHALLENGES) ? "\nExtra spaceship challenges" : "",
        (r & R2O_RACES) ? "\nExtra hoverbike races" : "",
        (r & R2O_ARENAS) ? "\nExtra arena challenges" : "",
        (r & R2O_COORDS) ? "\nShuffles coordinates" : ""
    );
    s_api->party_rules_publish(s_mod, s_code, (uint32_t)strlen(s_code), text);
}

static void on_party_rules(void* user, const void* data, uint32_t size) {
    (void)user;
    char line[96];

    if (data == NULL) {
        if (s_following) {
            s_following = 0;
            play_settings(&s_own_settings);
            log_line(OPENRAC_LOG_INFO, "out of the party: this game's own seed counts again");
        }

        return;
    }

    char code[RANDO_CODE_SIZE];
    rando_settings host;

    if (size >= sizeof code
        || (memcpy(code, data, size), code[size] = 0, !rando_decode(code, &host))
        || !host.rac2_code) {
        log_line(OPENRAC_LOG_WARN, "the host's seed cannot be read here");
        return;
    }

    // A host's seed needing hook points this game has not taken plays this game's own.
    if ((host.rac2 & ~s_own_settings.rac2) & (R2O_PLATINUM | R2O_MEGACORP | R2O_GADGETRON)) {
        log_line(
            OPENRAC_LOG_WARN,
            "the host's seed shuffles what this game's settings do not: "
            "turn on the same settings to follow it"
        );
        return;
    }

    if (!play_settings(&host)) {
        log_line(OPENRAC_LOG_ERROR, "no placement for the host's seed: this game's own counts");
        s_following = 0;
        play_settings(&s_own_settings);
        return;
    }

    s_following = 1;
    snprintf(line, sizeof line, "in a party: playing the host's seed %s", s_code);
    log_line(OPENRAC_LOG_INFO, line);
}

/* ---- start-up ---- */

/* A new random seed: the clock and an address, and each roll the one before (two new games in the
 * same clock tick get two seeds). */
static uint64_t fresh_seed(void) {
    static uint64_t s_rolls;
    rando_rng r = {
        (uint64_t)time(NULL) ^ ((uint64_t)clock() << 32) ^ (uint64_t)(uintptr_t)&r
        ^ (++s_rolls * 0x9E3779B97F4A7C15ull) ^ s_plan.settings.seed
    };
    return rando_next(&r);
}

/* The codes of the seeds a blank Seed setting rolled, one a line (seeds-rac2.txt). */
static void seed_history_load(void) {
    char dir[DIR_SIZE], path[PATH_SIZE];
    static char text[SEED_HISTORY_MAX * RANDO_CODE_SIZE + SEED_HISTORY_MAX];
    s_seed_history_count = 0;

    if (rando_data_dir(dir, sizeof dir) != 0) {
        return;
    }

    rando_join(path, sizeof path, dir, "seeds-rac2.txt");

    if (rando_read_file(path, text, sizeof text) != 0) {
        return;
    }

    for (char* line = strtok(text, "\r\n"); line != NULL; line = strtok(NULL, "\r\n")) {
        rando_settings check;

        if (s_seed_history_count < SEED_HISTORY_MAX && strlen(line) < RANDO_CODE_SIZE
            && rando_decode(line, &check)) {
            snprintf(s_seed_history[s_seed_history_count++], RANDO_CODE_SIZE, "%s", line);
        }
    }
}

static void seed_history_add(const char* code) {
    for (int k = 0; k < s_seed_history_count; ++k) {
        if (strcmp(s_seed_history[k], code) == 0) {
            return;
        }
    }

    if (s_seed_history_count == SEED_HISTORY_MAX) { /* the oldest goes */
        memmove(s_seed_history[0], s_seed_history[1], (SEED_HISTORY_MAX - 1) * RANDO_CODE_SIZE);
        --s_seed_history_count;
    }

    snprintf(s_seed_history[s_seed_history_count++], RANDO_CODE_SIZE, "%s", code);
    char dir[DIR_SIZE], path[PATH_SIZE];
    static char text[SEED_HISTORY_MAX * RANDO_CODE_SIZE + SEED_HISTORY_MAX];
    size_t n = 0;

    for (int k = 0; k < s_seed_history_count; ++k) {
        n += (size_t)snprintf(text + n, sizeof text - n, "%s\n", s_seed_history[k]);
    }

    if (rando_data_dir(dir, sizeof dir) == 0) {
        rando_join(path, sizeof path, dir, "seeds-rac2.txt");
        rando_write_file(path, text, n);
    }
}

static void write_files(int source) {
    char dir[DIR_SIZE], path[PATH_SIZE];
    static char spoiler[SPOILER_SIZE];

    if (rando_data_dir(dir, sizeof dir) != 0) {
        log_line(OPENRAC_LOG_WARN, "item randomizer: no data folder for the spoiler log");
        return;
    }

    if (source == SEED_FROM_NEW) {
        rando_join(path, sizeof path, dir, "seed-rac2.txt");
        rando_write_file(path, s_code, strlen(s_code));
    }

    const int spoil = s_api->setting_bool(s_mod, "spoiler_log");
    const size_t n =
        spoil ? r2_spoiler(&s_plan, ITEM_RANDOMIZER_VERSION, spoiler, sizeof spoiler) : 0;

    // The mod's page in the launcher shows the spoiler from its store, or says the setting is off.
    char store[PATH_SIZE];

    if (rando_store_dir(store, sizeof store) == 0) {
        rando_join(path, sizeof path, store, RANDO_SPOILER_STORE_RAC2);
        rando_write_spoiler_store(path, s_code, spoil ? spoiler : NULL);
    }

    if (spoil) {
        char name[64];
        snprintf(name, sizeof name, "spoiler-rac2-%s.txt", s_code);

        for (char* p = name; *p; ++p) {
            if (*p == ':') {
                *p = '_';
            }
        }

        rando_join(path, sizeof path, dir, name);
        rando_write_file(path, spoiler, n < sizeof spoiler ? n : sizeof spoiler - 1);
    }
}

/* Going Commando's own settings (R2O_*), from the launcher's. */
static uint16_t own_options(const openrac_api* api, openrac_mod* mod) {
    static const char* const k_starts[] = {"vanilla", "balanced", "non_broken", "unrestricted"};
    const char* start = api->setting_string(mod, "rac2_starting_weapons");
    unsigned choice = 0;

    for (unsigned k = 0; start != NULL && k < 4; ++k) {
        if (strcmp(start, k_starts[k]) == 0) {
            choice = k;
        }
    }

    const int platinum = api->setting_bool(mod, "shuffle_platinum_bolts");
    return (uint16_t)((platinum ? R2O_PLATINUM : 0)
                     | (platinum && api->setting_bool(mod, "platinum_bolt_progression")
                            ? R2O_PLATINUM_PROGRESSION
                            : 0)
                     | (api->setting_bool(mod, "randomize_megacorp_vendor") ? R2O_MEGACORP : 0)
                     | (api->setting_bool(mod, "randomize_gadgetron_vendor") ? R2O_GADGETRON : 0)
                     | (api->setting_bool(mod, "extra_spaceship_challenge_locations")
                            ? R2O_CHALLENGES
                            : 0)
                     | (api->setting_bool(mod, "extra_hoverbike_race_locations") ? R2O_RACES : 0)
                     | (api->setting_bool(mod, "extra_arena_challenge_locations") ? R2O_ARENAS : 0)
                     | (api->setting_bool(mod, "shuffle_coordinates") ? R2O_COORDS : 0)
                     | (choice << R2O_START_SHIFT));
}

#ifdef OPENRAC_UI_LIST
/* The Item Log, on the pause menu's Specials page (OpenRAC 1.43, ui_specials_item): each shuffled
 * place had, the last had first (s_order; those had before it was kept after, in the places'
 * order), its name on the left and what it gave on the right; put when the page comes up, so a
 * place had since shows the next time. */
#define LOG_ROWS                                                                                   \
    (r2_location_count < OPENRAC_UI_LIST_ITEMS_MAX ? r2_location_count : OPENRAC_UI_LIST_ITEMS_MAX)
static char s_log_names[OPENRAC_UI_LIST_ITEMS_MAX][48];
static char s_log_places[OPENRAC_UI_LIST_ITEMS_MAX][64];
static const char* s_log_values[OPENRAC_UI_LIST_ITEMS_MAX];
static openrac_ui_item s_log_items[OPENRAC_UI_LIST_ITEMS_MAX];

/* How much of place i's name is the place: up to its " - <the game's item>", when no other
 * place's name is the same up to there (else all of it). */
static size_t log_place_length(size_t i) {
    const char* name = r2_locations[i].name;
    const char* dash = strstr(name, " - ");

    if (dash == NULL) {
        return strlen(name);
    }

    const size_t n = (size_t)(dash - name);

    for (size_t j = 0; j < r2_location_count; ++j) {
        const char* other = r2_locations[j].name;

        if (j != i && strncmp(other, name, n) == 0
            && (other[n] == 0 || strncmp(other + n, " - ", 3) == 0)) {
            return strlen(name);
        }
    }

    return n;
}

/* A ship challenge's place by its number on its planet ("Feltzin: Challenge 2"; counted from 2, as
 * the planet's story fight keeps its own name), as its race's Platinum Bolt's ("Feltzin: Challenge 4
 * - Platinum Bolt"); 0 for another place. */
static int log_challenge_name(size_t i, char* out, size_t size) {
    const char* name = r2_locations[i].name;
    const char* colon = strchr(name, ':');

    if (colon == NULL) {
        return 0;
    }

    for (size_t j = 0; j < r2_location_count; ++j) {
        const r2_location* c = &r2_locations[j];
        const size_t n = strlen(c->name);

        if (c->kind != R2K_CHALLENGE || strncmp(name, c->name, n) != 0
            || (name[n] != 0 && strcmp(name + n, " - Platinum Bolt") != 0)) {
            continue;
        }

        snprintf(
            out, size, "%.*s: Challenge %d%s", (int)(colon - name), name, c->key % 3 + 2, name + n
        );
        return 1;
    }

    return 0;
}

static void log_row(uint32_t n, size_t i) {
    reward_text(s_plan.reward[i], s_log_names[n], sizeof s_log_names[n]);
    s_log_values[n] = s_log_names[n];

    if (!log_challenge_name(i, s_log_places[n], sizeof s_log_places[n])) {
        snprintf(
            s_log_places[n],
            sizeof s_log_places[n],
            "%.*s",
            (int)log_place_length(i),
            r2_locations[i].name
        );
    }

    const openrac_ui_item row = {OPENRAC_UI_CHOICE, 0, s_log_places[n], &s_log_values[n], 1, 0};
    s_log_items[n] = row;
}

static void log_page(void* user, int page, const openrac_ui_event* event) {
    (void)user;

    if (event->kind != OPENRAC_UI_SHOW) {
        return;
    }

    static uint8_t shown[ORDER_MAX];
    memset(shown, 0, sizeof shown);
    uint32_t n = 0;

    for (uint32_t k = s_order_count; rando_on() && k-- > 0 && n < (uint32_t)LOG_ROWS;) {
        const size_t i = s_order[k];

        if (!shown[i] && live(i) && had((int)i)) {
            shown[i] = 1;
            log_row(n++, i);
        }
    }

    for (size_t i = 0;
         rando_on() && i < r2_location_count && i < ORDER_MAX && n < (uint32_t)LOG_ROWS;
         ++i) {
        if (!shown[i] && live(i) && had((int)i)) {
            log_row(n++, i);
        }
    }

    if (n == 0) {
        const openrac_ui_item none = {OPENRAC_UI_TEXT, 0, "Nothing collected yet", NULL, 0, 0};
        s_log_items[n++] = none;
    }

    const openrac_ui_content content = {sizeof content, "Collected Items", s_log_items, n, NULL, 0};
    s_api->ui_set(s_mod, page, &content);
}

/* The Item Log's page and its item on the Specials page, where the port has them. */
static void log_add(const openrac_api* api, openrac_mod* mod) {
    if (api->api_minor < 43 || api->size < offsetof(openrac_api, ui_specials_item) + sizeof(void*)
        || api->ui_specials_item == NULL) {
        return;
    }

    const int page = api->ui_page(mod, OPENRAC_UI_LIST, log_page, NULL);

    if (page < 0 || api->ui_specials_item(mod, "Item Log", page) != OPENRAC_HOOK_OK) {
        log_line(
            OPENRAC_LOG_WARN, "item randomizer: the Item Log is off: the Specials page has no room"
        );
    }
}
#endif

/* A hook point the seed's settings need: 0 taken, else the mod fails with what to do. */
static int need_hook(
    const openrac_api* api,
    openrac_mod* mod,
    const char* id,
    const char* sig,
    void* replacement,
    void** original,
    const char* setting
) {
    if (api->hook(mod, id, sig, replacement, original) == OPENRAC_HOOK_OK) {
        return 0;
    }

    char reason[256];
    snprintf(
        reason,
        sizeof reason,
        "%s needs an OpenRAC with the hook point %s (the dev launcher "
        "for now): turn it off, or update OpenRAC",
        setting,
        id
    );
    api->fail(mod, reason);
    return 1;
}

int rac2_mod_load(const openrac_api* api, openrac_mod* mod) {
    s_api = api;
    s_notice_ticks = 0;
    s_mod = mod;
    s_give = NULL;
    s_equip = NULL;
    s_platinum = NULL;
    s_progress = NULL;
    s_giving = 0;
    s_standin_count = 0;
    s_loads = 0xFFFFFFFFu;
    s_known_loads = 0xFFFFFFFFu;
    s_slots = 0;
    s_slots_loads = 0xFFFFFFFFu;
    s_told = -1;
    s_told_tag = 0;
    s_level = -1;
    s_shack_pending = 0;

    s_disc = r2_disc_of(api->version);

    if (s_disc == NULL) {
        api->fail(mod, "the item randomizer does not know this Going Commando disc");
        return 1;
    }

    char dir[DIR_SIZE], path[PATH_SIZE], remembered[64] = "";
    int have_remembered = 0;

    if (rando_data_dir(dir, sizeof dir) == 0) {
        rando_join(path, sizeof path, dir, "seed-rac2.txt");
        have_remembered = rando_read_file(path, remembered, sizeof remembered) == 0;
    }

    const rando_options options = {
        api->setting_string(mod, "seed"),
        api->setting_bool(mod, "shuffle_weapons"),
        api->setting_bool(mod, "shuffle_gadgets"),
        0,
        0,
        0,
        1,
        api->setting_string(mod, "difficulty"),
        0,
        0,
        0,
        0,
        NULL,
    };
    rando_settings settings;
    const int source =
        rando_settings_of(&options, have_remembered ? remembered : NULL, fresh_seed(), &settings);

    if (source == SEED_FROM_CODE && !settings.rac2_code) {
        api->fail(
            mod,
            "This seed code is from an item randomizer before 2.7 or from Ratchet & Clank: "
            "Going Commando codes start with C now. Clear the Seed setting, or use a "
            "new code."
        );
        return 1;
    }

    if (source != SEED_FROM_CODE) {
        settings.rac2_code = 1;
        settings.rac2 = own_options(api, mod);
    }

    settings.pools &= (uint8_t)(POOL_GADGETS | POOL_WEAPONS);

    if (!play_settings(&settings)) {
        api->fail(mod, "no placement for these settings (please report them)");
        return 1;
    }

    s_own_settings = s_plan.settings;
    s_own_tag = seed_tag();
    s_new_game_only = api->setting_bool(mod, "new_game_only");
    s_item_puzzles = api->setting_bool(mod, "item_puzzles");
    s_seed_blank = source == SEED_FROM_REMEMBERED || source == SEED_FROM_NEW;
    seed_history_load();

    if (s_seed_blank) {
        seed_history_add(s_code); /* the remembered seed's saves (from before 2.7's history) too */
    }

    s_following = 0;

    const unsigned r = s_plan.settings.rac2;

    if ((r & (R2O_MEGACORP | R2O_GADGETRON | R2O_COORDS)) && !reward_save_host(api)) {
        api->fail(
            mod,
            "Randomize Megacorp Vendor, Randomize Gadgetron Vendor and Shuffle coordinates "
            "need OpenRAC 1.16 save-data support."
        );
        return 1;
    }

    // Every hook a seed can use: a party's host may bring one that shuffles something.
    if (api->hook(mod, "rac2.item.give", "void(i32)", (void*)give_hook, (void**)&s_give)
            != OPENRAC_HOOK_OK
        || api->hook(mod, "rac2.item.equip", "i32(i32)", (void*)equip_hook, (void**)&s_equip)
               != OPENRAC_HOOK_OK) {
        return 1;
    }

    for (size_t k = 0; k < sizeof k_givers / sizeof k_givers[0]; ++k) {
        if (need_hook(
                api,
                mod,
                k_givers[k].name,
                "void(u32)",
                k_givers[k].replacement,
                k_givers[k].original,
                "The item randomizer's Going Commando"
            )) {
            return 1;
        }
    }

    // Boldan's Nanotech at any hour: the clock's update, an OpenRAC with its hook point; each tick too.
    s_boldan = api->setting_bool(mod, "boldan_nanotech_any_hour");
    s_skip_clank = api->setting_bool(mod, "skip_clank_sections");
    s_boldan_disc = bn_disc_of(api->version);
    s_boldan_clock = NULL;

    if (s_boldan) {
        try_hook(
            api,
            mod,
            "rac2.moby.boldan_clock.update",
            "void(u32)",
            (void*)boldan_clock_hook,
            (void**)&s_boldan_clock
        );
    }

    // New Game: a blank Seed setting rolls a new game its own seed there.
    s_trigger = NULL;
    try_hook(api, mod, "rac2.save.new_game", "void()", (void*)new_game_hook, (void**)&s_new_game);
    // The vendors, the NPCs and the spaceship challenges name the rewards (rac2_text.inc).
    text_install(api, mod);
    // The Thruster-Pack hovers without the Heli-Pack (an OpenRAC without the hook point: it does not).
    s_hero_update = NULL;

    if (!try_hook(
            api,
            mod,
            "rac2.player.update",
            "void()",
            (void*)hero_update_hook,
            (void**)&s_hero_update
        )) {
        log_line(
            OPENRAC_LOG_WARN,
            "item randomizer: the Thruster-Pack hovers only with the Heli-Pack "
            "had too: this OpenRAC has no hook point rac2.player.update"
        );
    }

    s_plumber = NULL;

    if (s_location_of[R2_QWARK_STATUETTE] >= 0 && s_plan.shuffled[s_location_of[R2_QWARK_STATUETTE]]
        && need_hook(
            api,
            mod,
            "rac2.moby.prison_plumber.update",
            "void(i32)",
            (void*)plumber_hook,
            (void**)&s_plumber,
            "Shuffle gadgets (Aranos Prison's plumber)"
        )) {
        return 1;
    }

    if (need_hook(
            api,
            mod,
            "rac2.hero.update_collection_progress",
            "void()",
            (void*)progress_hook,
            (void**)&s_progress,
            "The Nanotech Boosts (in every Going Commando seed)"
        )) {
        return 1;
    }

    if ((r & R2O_PLATINUM)
        && need_hook(
            api,
            mod,
            "rac2.collectibles.platinum_count",
            "i32()",
            (void*)platinum_hook,
            (void**)&s_platinum,
            "Shuffle platinum bolts"
        )) {
        return 1;
    }

    if ((r & (R2O_MEGACORP | R2O_GADGETRON)) && vendor_install(api, mod)) {
        return 1;
    }

    if (reward_save_host(api) != NULL) {
        reward_save_host(api)->on_save_data(mod, save_loaded, NULL);
    }

    tweaks_install(api, mod);

    s_shack_from = -1;
    s_trip_from = -1;
    s_trip_sent = 0xFFFFFFFFu;
    s_cell_in = 0;
    s_parts_loads = 0xFFFFFFFFu;
    s_parts_level = -1;
    s_parts_playing = 0;
    s_moby_base = 0;
    s_moby_base_loads = 0xFFFFFFFFu;
    s_tick_loads = 0xFFFFFFFFu;
    s_shack_sent = 0xFFFFFFFFu;
    s_unlock = NULL;
    s_shack_start = api->setting_bool(mod, "start_at_ship_shack");

    if (r & R2O_COORDS) {
        // A game with its coordinates shuffled starts at the Ship Shack: nothing else is its start.
        s_shack_start = 1;

        if (api->play_travel == NULL) {
            api->fail(mod, "Shuffle coordinates needs an OpenRAC that can travel (mod API 1.8)");
            return 1;
        }

        if (need_hook(
                api,
                mod,
                "rac2.planet.unlock",
                "void(i32)",
                (void*)unlock_hook,
                (void**)&s_unlock,
                "Shuffle coordinates"
            )) {
            return 1;
        }

        // The reward trigger's hook point (an OpenRAC after SDK 1.42.1): without it, coords_hold.
        try_hook(
            api,
            mod,
            "rac2.moby.item_reward_trigger.update",
            "void(u32)",
            (void*)trigger_hook,
            (void**)&s_trigger
        );
    } else if (
        s_shack_start
        && (api->play_travel == NULL
            || !try_hook(
                api, mod, "rac2.planet.unlock", "void(i32)", (void*)unlock_hook, (void**)&s_unlock
            ))
    ) {
        log_line(
            OPENRAC_LOG_WARN,
            "Start at the Ship Shack is off: it needs an OpenRAC with travel "
            "and the hook point rac2.planet.unlock"
        );
        s_shack_start = 0;
    }

    memset(&s_shack_keys, 0, sizeof s_shack_keys);

    if (!ship_shortcut_parse(&s_shack_keys, api->setting_string(mod, "ship_shack_buttons"))) {
        log_line(
            OPENRAC_LOG_WARN, "Ship Shack buttons are off: the button combination cannot be read"
        );
    }

    if (api->on_pad != NULL) {
        api->on_pad(mod, pad_hook, NULL);
    }

    s_reward_models = api->setting_bool(mod, "reward_models");

    if (s_reward_models && rm_install(api, mod, NULL, reward_model_resolve, reward_model_address)) {
        api->fail(
            mod,
            "Reward models need OpenRAC 1.35 model rendering and the RAC2 vendor preview/draw "
            "hooks. Turn Reward models off or update OpenRAC."
        );
        return 1;
    }

    api->on_frame(mod, each_tick, NULL);
#ifdef OPENRAC_UI_LIST
    log_add(api, mod);
#endif

    if (api->api_minor >= 14 && api->party_rules_publish != NULL && api->on_party_rules != NULL) {
        publish_rules();
        api->on_party_rules(mod, on_party_rules, NULL);
    }

    char line[200];
    snprintf(
        line,
        sizeof line,
        "item randomizer: Going Commando, seed code %s, logic %s%s",
        s_code,
        rando_difficulty_name(s_plan.settings.difficulty),
        s_new_game_only ? ", new games only" : ""
    );
    log_line(OPENRAC_LOG_INFO, line);
    write_files(source);
    return 0;
}

/* The presentation option is local and never changes the seed's placement. */
static int reward_model_resolve(void* context, int kind, int level, int key) {
    size_t i;
    (void)context;

    if (!s_reward_models || !rando_on()) {
        return -1;
    }

    for (i = 0; i < r2_location_count; ++i) {
        const r2_location* l = &r2_locations[i];
        r2_reward r;

        if (l->kind != kind || l->key != key || (level >= 0 && l->level != level) || !live(i)
            || had((int)i)) {
            continue;
        }

        r = s_plan.reward[i];

        switch (r.kind) {
            case R2R_ITEM:
                return rm_game_item(r.value);
            case R2R_PLATINUM:
                return 18;
            case R2R_COORD:
                return 0;
            case R2R_NANOTECH:
                return 19;
            case R2R_BOLTS:
                return 96;
            case R2R_WRENCH:
                return 97;
            case R2R_PART:
                return 98;
            default:
                return -1;
        }
    }

    return -1;
}

static uint32_t reward_model_address(void* context, uint32_t primary) {
    uint32_t value = primary;
    (void)context;

    switch (primary) {
        case 0x21F240u:
            value = s_disc->vendor;
            break;
        case 0x1A8BB0u:
            value = s_disc->screen;
            break;
        case 0x239BA0u:
            value = s_disc->weapon_table;
            break;
        case 0x139568u:
            value = s_disc->subid;
            break;
        case 0x1B1B5Cu:
            if (!strcmp(s_api->version, "ntsc2")) {
                value -= 0x80;
            }

            break;
    }

    return s_api->relocate_data(value);
}
