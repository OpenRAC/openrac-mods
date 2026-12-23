/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The item randomizer's seed code and random numbers (rando.h). The code packs the settings and
 * the seed into text so that a shared code reproduces a whole game; the random numbers are
 * SplitMix64, written out here so that a seed gives the same placement on every system. Both use
 * integer arithmetic only, with no dependence on the platform's libc random functions.
 *
 * A code is 60 bits written as 12 characters of Crockford's base 32 (0-9 and the letters but
 * I, L, O and U), in three groups: "7KQ2-9XMB-4TRA". From the top bit down:
 *
 *   4 bits  the format (RANDO_CODE_FORMAT and on): a later mod refuses a code it does not know.
 *           2 to 5 are codes made before the Items-menu pool, which keep its gadget rows: 2 plus
 *           1 for NPC coordinates and 2 for gold cases. 6 to 13 are the codes made since: 6
 *           plus 1 for the Items-menu pool, 2 for NPC coordinates and 4 for gold cases.
 *   2 bits  the difficulty
 *   1 bit   keep the starting gear
 *   5 bits  the pools
 *   40 bits the seed
 *   8 bits  a checksum of the 52 above (a mistyped character is caught)
 *
 * Random-start codes wrap this unchanged payload in an R: prefix, and random starting weapons in
 * N: (Non-Broken) or U: (Unrestricted) after it; their payload has the starting gear's bit set.
 * Gold bolts that may hold progression add G: after them, and Panda291's RAC1 options X: last, four
 * characters (20 bits, from the lowest: 3 the gadget rows kept, 1 the skill points, 2 the vendor
 * logic, 2 the progressive weapons, 2 the progressive packs, 2 the progressive nanotech, 6 the gold
 * bolt pack, 1 Random Item as the starting weapon, 1 unused and 0). A code whose options are all
 * as before them has no X:, so it reads and places as it did.
 * Normal codes retain their original encoding and placement stream.
 *
 * So a code says the whole game: two players with the same code get the same placement, whatever
 * their other settings.
 */
#include <string.h>

#include "rando.h"

/* ---- constants ---- */

/* The code's layout (see the table above), counted in bits from the lowest bit of the code. */
#define CODE_CHARS 12            /* characters in a code, not counting hyphens */
#define CODE_GROUP 4             /* characters between hyphens */
#define CODE_CHAR_BITS 5         /* one base 32 character */
#define CODE_CHAR_MASK 31u       /* the value of one base 32 character */
#define CODE_BITS 60             /* CODE_CHARS * CODE_CHAR_BITS */
#define CODE_CHECKSUM_BITS 8     /* the checksum below the payload */
#define CODE_CHECKSUM_MASK 0xFFu /* the checksum's own bits */
#define CODE_FORMAT_SHIFT 48     /* the format sits at 48..51 of the payload */
#define CODE_DIFFICULTY_SHIFT 46 /* the difficulty at 46..47 */
#define CODE_DIFFICULTY_MASK 3u  /* two bits */
#define CODE_KEEP_SHIFT 45       /* keep the starting gear, one bit at 45 */
#define CODE_KEEP_MASK 1u        /* one bit */
#define CODE_POOLS_SHIFT 40      /* the pools at 40..44; the seed fills 0..39 */
#define CODE_FORMAT_ITEMS 6      /* the first format with the Items-menu pool's rows */
#define CODE_FORMAT_LAST 13      /* the last format this mod knows */

/* The checksum's salt: "RAC1" in ASCII, mixed with the payload before the hash (assumed). */
#define CODE_CHECKSUM_SALT 0x52414331u

/* SplitMix64's constants (documented: Steele, Lea and Flood, "Fast splittable pseudorandom number
 * generators", 2014, as the reference implementation writes them). */
#define SPLITMIX_GAMMA 0x9E3779B97F4A7C15ull
#define SPLITMIX_MUL_1 0xBF58476D1CE4E5B9ull
#define SPLITMIX_MUL_2 0x94D049BB133111EBull

/* 64-bit FNV-1a's offset basis and prime (documented: the FNV hash's published parameters). */
#define FNV64_OFFSET 0xCBF29CE484222325ull
#define FNV64_PRIME 0x100000001B3ull

/* The X: prefix's fields, counted from its lowest bit. */
#define EXT_CHARS 4
#define EXT_KEEP_SHIFT 0
#define EXT_SKILL_SHIFT 3
#define EXT_VENDOR_SHIFT 4
#define EXT_WEAPONS_SHIFT 6
#define EXT_PACKS_SHIFT 8
#define EXT_NANOTECH_SHIFT 10
#define EXT_GOLD_PACK_SHIFT 12
#define EXT_RANDOM_ITEM_SHIFT 18
#define EXT_UNUSED_SHIFT 19

/* The longest "seed" word read; a longer one is cut here. */
#define WORD_MAX 64

/* Crockford's base 32: the digits and the letters but I, L, O and U. */
static const char k_alphabet[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

/* The difficulties' names, indexed by DIFFICULTY_*. */
static const char* const k_difficulties[] = {"relaxed", "standard", "expert"};

/* ---- random numbers ---- */

/* The next 64 random bits of the generator, advancing its state. */
uint64_t rando_next(rando_rng* r) {
    uint64_t z = (r->state += SPLITMIX_GAMMA);
    z = (z ^ (z >> 30)) * SPLITMIX_MUL_1;
    z = (z ^ (z >> 27)) * SPLITMIX_MUL_2;
    return z ^ (z >> 31);
}

/* A number in 0..n-1 (n > 0) without modulo bias. */
uint32_t rando_below(rando_rng* r, uint32_t n) {
    // The largest multiple of n below 2^32: draws above it are drawn again.
    const uint32_t limit = (uint32_t)(0x100000000ull - (0x100000000ull % n));

    // Draw until a draw is below the limit; a limit of 0 means every draw is fine.
    for (;;) {
        const uint32_t x = (uint32_t)(rando_next(r) >> 32);

        // A limit of 0 means n divides 2^32, so every draw is unbiased already.
        if (limit == 0 || x < limit) {
            return x % n;
        }
    }
}

/* ---- the seed code ---- */

/* The code's checksum byte for a payload: the top byte of one generator draw seeded with it. */
static uint8_t checksum(uint64_t payload) {
    rando_rng r = {payload ^ CODE_CHECKSUM_SALT};
    return (uint8_t)(rando_next(&r) >> 56);
}

/* The format of the settings' code: the pools past POOL_ALL, and which rows the code means. */
static unsigned code_format(const rando_settings* s) {
    if (s->legacy_items) {
        return RANDO_CODE_FORMAT + ((s->pools >> 5) & 3u);
    }
    return CODE_FORMAT_ITEMS + ((s->pools & POOL_ITEMS) ? 1u : 0u)
           + ((s->pools & POOL_NPC_INFOBOTS) ? 2u : 0u) + ((s->pools & POOL_GOLD_WEAPONS) ? 4u : 0u);
}

/* The 52 bits above the checksum: format, difficulty, starting gear, pools and seed. */
static uint64_t payload_of(const rando_settings* s) {
    return ((uint64_t)code_format(s) << CODE_FORMAT_SHIFT)
           | ((uint64_t)(s->difficulty & CODE_DIFFICULTY_MASK) << CODE_DIFFICULTY_SHIFT)
           | ((uint64_t)(s->keep_start & CODE_KEEP_MASK) << CODE_KEEP_SHIFT)
           | ((uint64_t)(s->pools & POOL_ALL) << CODE_POOLS_SHIFT) | (s->seed & RANDO_SEED_MASK);
}

/* Going Commando's settings in the checksum, so a mistyped prefix is no code; nothing for others.
 * Their ninth and tenth bits (R2O_RACES, R2O_ARENAS, since 2.9) are bits 63 and 53, so a code
 * without them is as before. */
static uint64_t rac2_salt(int rac2_code, int rac2) {
    return rac2_code ? (uint64_t)(0x100 | (rac2 & 0xFF)) << 54 | (uint64_t)((rac2 >> 8) & 1) << 63
                           | (uint64_t)((rac2 >> 9) & 1) << 53
                     : 0;
}

/* Panda291's RAC1 options as the X: prefix's 20 bits; 0 when all are as a code before them meant. */
static uint32_t ext_of(const rando_settings* s) {
    if (s->rac2_code) return 0;
    const int random_item = s->keep_start && s->start_weapons == RANDO_START_WEAPONS_RANDOM_ITEM;
    return ((uint32_t)(s->keep_gadgets & 7u) << EXT_KEEP_SHIFT)
           | ((uint32_t)(s->skill_points != 0) << EXT_SKILL_SHIFT)
           | ((uint32_t)(s->vendor_logic & 3u) << EXT_VENDOR_SHIFT)
           | ((uint32_t)(s->progressive_weapons & 3u) << EXT_WEAPONS_SHIFT)
           | ((uint32_t)(s->progressive_packs & 3u) << EXT_PACKS_SHIFT)
           | ((uint32_t)(s->progressive_nanotech & 3u) << EXT_NANOTECH_SHIFT)
           | ((uint32_t)(s->gold_pack > 1 ? s->gold_pack & 63u : 0u) << EXT_GOLD_PACK_SHIFT)
           | ((uint32_t)random_item << EXT_RANDOM_ITEM_SHIFT);
}

/* The X: prefix in the checksum, so a mistyped one is no code; nothing for a code without one. */
static uint64_t ext_salt(uint32_t ext) {
    return ext ? (uint64_t)(0x100000u | ext) << 31 : 0;
}

void rando_settings_normalize(rando_settings* s) {
    if (s->rac2_code) {
        s->keep_gadgets = s->skill_points = s->vendor_logic = 0;
        s->progressive_weapons = s->progressive_packs = s->progressive_nanotech = s->gold_pack = 0;
        return;
    }
    s->keep_gadgets &= RANDO_KEEP_PACKS | RANDO_KEEP_HELMETS | RANDO_KEEP_BOOTS;
    s->skill_points = s->skill_points != 0;
    if (s->vendor_logic > RANDO_VENDOR_LOGIC_METAL_DETECTOR) s->vendor_logic = RANDO_VENDOR_LOGIC_NONE;
    if (s->progressive_weapons > RANDO_PROGRESSIVE_WEAPONS_PROGRESSIVE
        || (s->progressive_weapons == RANDO_PROGRESSIVE_WEAPONS_PROGRESSIVE
            && !(s->pools & POOL_GOLD_WEAPONS))) {
        // A weapon's second copy is its gold case's: with the cases not shuffled there is none.
        s->progressive_weapons = RANDO_PROGRESSIVE_WEAPONS_NORMAL;
    }
    if (s->progressive_packs > RANDO_PROGRESSIVE_ORDER_RANDOM) s->progressive_packs = 0;
    if (s->progressive_nanotech > RANDO_PROGRESSIVE_ORDER_RANDOM) s->progressive_nanotech = 0;
    if (s->gold_pack > RANDO_GOLD_PACK_MAX) s->gold_pack = RANDO_GOLD_PACK_MAX;
    if (s->gold_pack <= 1 || !(s->pools & POOL_GOLD)) s->gold_pack = 0;
    if (!s->keep_start || s->start_weapons > RANDO_START_WEAPONS_RANDOM_ITEM) {
        s->start_weapons = RANDO_START_WEAPONS_NONE;
    }
}

/* Writes the settings' code, "XXXX-XXXX-XXXX", into out. */
void rando_encode(const rando_settings* s, char out[RANDO_CODE_SIZE]) {
    const uint64_t payload = payload_of(s);
    const uint32_t ext = ext_of(s);
    const uint64_t bits = (payload << CODE_CHECKSUM_BITS)
                          | checksum(payload ^ rac2_salt(s->rac2_code, s->rac2) ^ ext_salt(ext));
    int o = 0;
    // Going Commando's seeds: "C", its settings in two characters, ":".
    if (s->rac2_code) {
        out[o++] = 'C';
        out[o++] = k_alphabet[(s->rac2 >> CODE_CHAR_BITS) & CODE_CHAR_MASK];
        out[o++] = k_alphabet[s->rac2 & CODE_CHAR_MASK];
        out[o++] = ':';
    }
    if (s->random_start) { out[o++] = 'R'; out[o++] = ':'; }
    if (s->keep_start && s->start_weapons == RANDO_START_WEAPONS_NON_BROKEN) {
        out[o++] = 'N'; out[o++] = ':';
    } else if (s->keep_start && s->start_weapons == RANDO_START_WEAPONS_UNRESTRICTED) {
        out[o++] = 'U'; out[o++] = ':';
    }
    if (s->gold_progression) { out[o++] = 'G'; out[o++] = ':'; }
    if (ext) {
        out[o++] = 'X';
        for (int i = EXT_CHARS - 1; i >= 0; --i) {
            out[o++] = k_alphabet[(ext >> (CODE_CHAR_BITS * i)) & CODE_CHAR_MASK];
        }
        out[o++] = ':';
    }

    // One base 32 character at a time, from the top of the code.
    for (int i = 0; i < CODE_CHARS; ++i) {
        // A hyphen before the second and third group makes the code easier to read and copy.
        if (i == CODE_GROUP || i == 2 * CODE_GROUP) {
            out[o++] = '-';
        }

        out[o++] = k_alphabet[(bits >> (CODE_BITS - CODE_CHAR_BITS * (i + 1))) & CODE_CHAR_MASK];
    }

    out[o] = 0;
}

/* The value of one code character, with the look-alikes folded (o is 0, i and l are 1); -1 when
 * c is not a digit of the alphabet. */
static int digit(char c) {
    // Lower case reads as upper case.
    if (c >= 'a' && c <= 'z') {
        c = (char)(c - 'a' + 'A');
    }

    // The alphabet has no O, so a typed O is the digit zero.
    if (c == 'O') {
        return 0;
    }

    // The alphabet has no I or L, so a typed one is the digit one.
    if (c == 'I' || c == 'L') {
        return 1;
    }

    const char* p = c != 0 ? strchr(k_alphabet, c) : 0;
    return p != 0 ? (int)(p - k_alphabet) : -1;
}

/* Reads a code into *s; 1 when text is one, 0 when it is not or its checksum or format is wrong.
 * *s is left alone on 0. */
int rando_decode(const char* text, rando_settings* s) {
    uint64_t bits = 0;
    int random_start = 0;
    int rac2_code = 0, rac2 = 0;
    while (*text == ' ') ++text;
    if ((text[0] == 'C' || text[0] == 'c') && text[1] && text[2] && text[3] == ':') {
        const int hi = digit(text[1]), lo = digit(text[2]);
        if (hi < 0 || lo < 0) {
            return 0;
        }
        rac2 = (hi << CODE_CHAR_BITS) | lo;
        if (rac2 & ~0x3FF) {
            return 0;
        }
        rac2_code = 1;
        text += 4;
    }
    if ((text[0] == 'R' || text[0] == 'r') && text[1] == ':') {
        random_start = 1; text += 2;
    }
    int start_weapons = RANDO_START_WEAPONS_NONE;
    if ((text[0] == 'N' || text[0] == 'n') && text[1] == ':') {
        start_weapons = RANDO_START_WEAPONS_NON_BROKEN; text += 2;
    } else if ((text[0] == 'U' || text[0] == 'u') && text[1] == ':') {
        start_weapons = RANDO_START_WEAPONS_UNRESTRICTED; text += 2;
    }
    int gold_progression = 0;
    if ((text[0] == 'G' || text[0] == 'g') && text[1] == ':') {
        gold_progression = 1; text += 2;
    }
    uint32_t ext = 0;
    if ((text[0] == 'X' || text[0] == 'x') && text[1] && text[2] && text[3] && text[4]
        && text[5] == ':') {
        for (int i = 1; i <= EXT_CHARS; ++i) {
            const int d = digit(text[i]);
            if (d < 0) {
                return 0;
            }
            ext = (ext << CODE_CHAR_BITS) | (uint32_t)d;
        }
        // An X: with nothing in it, or with a field no option has, is not one this mod wrote.
        if (ext == 0 || rac2_code || (ext >> EXT_UNUSED_SHIFT) != 0
            || ((ext >> EXT_VENDOR_SHIFT) & 3u) > RANDO_VENDOR_LOGIC_METAL_DETECTOR
            || ((ext >> EXT_WEAPONS_SHIFT) & 3u) > RANDO_PROGRESSIVE_WEAPONS_PROGRESSIVE
            || ((ext >> EXT_GOLD_PACK_SHIFT) & 63u) == 1
            || ((ext >> EXT_GOLD_PACK_SHIFT) & 63u) > RANDO_GOLD_PACK_MAX) {
            return 0;
        }
        text += 6;
    }
    int n = 0;

    // Each character of the text, read as a base 32 digit.
    for (const char* p = text; *p != 0; ++p) {
        // Hyphens and spaces only group the code for reading.
        if (*p == '-' || *p == ' ') {
            continue;
        }

        const int d = digit(*p);

        // A character that is no digit, or a thirteenth one, means this is not a code.
        if (d < 0 || n == CODE_CHARS) {
            return 0;
        }

        bits = (bits << CODE_CHAR_BITS) | (uint64_t)d;
        ++n;
    }

    // A code is exactly twelve characters.
    if (n != CODE_CHARS) {
        return 0;
    }

    const uint64_t payload = bits >> CODE_CHECKSUM_BITS;

    // A wrong checksum is a mistyped character; a wrong format is a code of a later mod.
    if ((uint8_t)(bits & CODE_CHECKSUM_MASK)
            != checksum(payload ^ rac2_salt(rac2_code, rac2) ^ ext_salt(ext))
        || (payload >> CODE_FORMAT_SHIFT) < RANDO_CODE_FORMAT
        || (payload >> CODE_FORMAT_SHIFT) > CODE_FORMAT_LAST) {
        return 0;
    }

    const int difficulty = (int)((payload >> CODE_DIFFICULTY_SHIFT) & CODE_DIFFICULTY_MASK);

    // Two bits hold a fourth value that no difficulty uses.
    if (difficulty > DIFFICULTY_EXPERT) {
        return 0;
    }

    const int keep_start = (int)((payload >> CODE_KEEP_SHIFT) & CODE_KEEP_MASK);

    // A starting weapon is given at a start that is not shuffled.
    if (start_weapons != RANDO_START_WEAPONS_NONE && !keep_start) {
        return 0;
    }

    // Gold bolts that may hold progression are shuffled ones.
    if (gold_progression && !((payload >> CODE_POOLS_SHIFT) & POOL_GOLD)) {
        return 0;
    }

    // Random Item is a starting weapon too: given at a kept start, and alone.
    const int random_item = (int)((ext >> EXT_RANDOM_ITEM_SHIFT) & 1u);
    if (random_item && (!keep_start || start_weapons != RANDO_START_WEAPONS_NONE)) {
        return 0;
    }
    if (random_item) {
        start_weapons = RANDO_START_WEAPONS_RANDOM_ITEM;
    }

    // Read into a copy: *s changes only for a code.
    rando_settings read = *s;
    rando_settings* const dst = s;
    s = &read;
    s->rac2_code = (uint8_t)rac2_code;
    s->rac2 = (uint16_t)rac2;
    s->random_start = (uint8_t)random_start;
    s->start_weapons = (uint8_t)start_weapons;
    s->gold_progression = (uint8_t)gold_progression;
    s->difficulty = (uint8_t)difficulty;
    s->keep_start = (uint8_t)keep_start;
    s->pools = (uint8_t)((payload >> CODE_POOLS_SHIFT) & POOL_ALL);
    const unsigned format = (unsigned)(payload >> CODE_FORMAT_SHIFT);
    s->legacy_items = format < CODE_FORMAT_ITEMS;
    if (s->legacy_items) {
        s->pools |= (uint8_t)((format - RANDO_CODE_FORMAT) << 5); /* NPC coordinates, gold cases */
    } else {
        const unsigned extra = format - CODE_FORMAT_ITEMS;
        s->pools |= (uint8_t)(((extra & 1u) ? POOL_ITEMS : 0) | ((extra & 2u) ? POOL_NPC_INFOBOTS : 0)
                              | ((extra & 4u) ? POOL_GOLD_WEAPONS : 0));
    }
    s->seed = payload & RANDO_SEED_MASK;
    s->keep_gadgets = (uint8_t)((ext >> EXT_KEEP_SHIFT) & 7u);
    s->skill_points = (uint8_t)((ext >> EXT_SKILL_SHIFT) & 1u);
    s->vendor_logic = (uint8_t)((ext >> EXT_VENDOR_SHIFT) & 3u);
    s->progressive_weapons = (uint8_t)((ext >> EXT_WEAPONS_SHIFT) & 3u);
    s->progressive_packs = (uint8_t)((ext >> EXT_PACKS_SHIFT) & 3u);
    s->progressive_nanotech = (uint8_t)((ext >> EXT_NANOTECH_SHIFT) & 3u);
    s->gold_pack = (uint8_t)((ext >> EXT_GOLD_PACK_SHIFT) & 63u);
    // A field the settings could not have (a gold bolt pack without the gold bolts shuffled,
    // progressive weapons without the gold cases): not a code this mod wrote.
    rando_settings normal = *s;
    rando_settings_normalize(&normal);
    if (memcmp(&normal, s, sizeof normal) != 0) {
        return 0;
    }
    *dst = read;
    return 1;
}

/* A word's seed: 64-bit FNV-1a of its bytes, folded to the seed's 40 bits. */
uint64_t rando_seed_of_text(const char* text) {
    uint64_t h = FNV64_OFFSET;

    // Each byte of the word goes into the hash.
    for (const unsigned char* p = (const unsigned char*)text; *p != 0; ++p) {
        h = (h ^ *p) * FNV64_PRIME;
    }

    return (h ^ (h >> RANDO_SEED_BITS)) & RANDO_SEED_MASK;
}

/* Reads the "seed" setting: 2 for a code (*s is the code's), 1 for a word (s->seed its hash, the
 * other fields as given), 0 for a blank setting (*s unchanged). */
int rando_parse_seed_setting(const char* text, rando_settings* s) {
    // A null setting is blank.
    if (text == 0) {
        return 0;
    }

    // Spaces around the setting are cut, so a pasted code or word with them reads the same.
    while (*text == ' ') {
        ++text;
    }

    size_t n = strlen(text);

    // Trailing spaces are cut too.
    while (n > 0 && text[n - 1] == ' ') {
        --n;
    }

    // A blank setting asks for a random seed.
    if (n == 0) {
        return 0;
    }

    char word[WORD_MAX];

    // A word longer than the buffer is cut, so a very long setting still gives a seed.
    if (n >= sizeof word) {
        n = sizeof word - 1;
    }

    memcpy(word, text, n);
    word[n] = 0;

    // A code carries its own settings and wins over the word reading.
    if (rando_decode(word, s)) {
        return 2;
    }

    s->seed = rando_seed_of_text(word);
    return 1;
}

/* ---- the seed tag ---- */

uint32_t rando_seed_tag(const char* code) {
    uint64_t h = 1469598103934665603ull;

    // FNV-1a over the code's bytes, as written ("XXXX-XXXX-XXXX").
    for (const char* p = code != NULL ? code : ""; *p != 0; ++p) {
        h = (h ^ (uint8_t)*p) * 1099511628211ull;
    }

    const uint32_t tag = (uint32_t)(h ^ (h >> 32));
    return tag != 0 ? tag : 1u;
}

/* ---- the difficulties ---- */

/* The difficulty's name for the log and the spoiler; "standard" for a value out of range. */
const char* rando_difficulty_name(int difficulty) {
    return difficulty >= 0 && difficulty <= DIFFICULTY_EXPERT ? k_difficulties[difficulty]
                                                              : "standard";
}

/* The difficulty named name (DIFFICULTY_*), or -1 when name is null or none. */
int rando_difficulty_of_name(const char* name) {
    // The difficulty whose name matches.
    for (int i = 0; name != 0 && i <= DIFFICULTY_EXPERT; ++i) {
        // The name matches this difficulty's: its index is the value.
        if (strcmp(name, k_difficulties[i]) == 0) {
            return i;
        }
    }

    return -1;
}
