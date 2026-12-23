/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando's texts of what a shuffled place gives (included by rac2.c): where the game names
 * the item it sells or pays, it names the seed's reward there instead, through the game's text of
 * an id (rac2.text.by_id, Text_ById: every label, name and description the game prints asks it).
 *
 *   - The vendors: the row under the cursor, a slot not bought: its name (its weapon record's +0x08)
 *     is the reward's, and its description (+0x46) the reward's own when it is an item.
 *   - The NPCs' sales and the other givers: while a giver's update runs (giver()), a text that holds
 *     the name of the item it gives holds the reward's name there instead (its prompt, its price
 *     line), in the game's own words around it.
 *   - The spaceship challenges' menus (Feltzin's, Hrugis Cloud's, Gorn's): a challenge's reward line
 *     (the text after its title) names the reward of its place, in the game's words before the
 *     number ("Reward: "). The first challenge's menu draws that line only for a replay's bolts, so
 *     before its first win its description ends with it, in two slots side by side for its length.
 *   - The hoverbike races' menus (Barlow's, Joba's): the first race's reward line, its "Prize:",
 *     names its place's reward alone ("Prize: X"), and so does each other race's with Extra
 *     Hoverbike Race Locations, until it is won. The line is the game's "%s %d %s" (the word, the
 *     bolts it pays), or its "%s ?" for a prize of no bolts (Joba's first, the first time): both are
 *     cut after the "%s" while the line is drawn. Each level keeps its own race index: Joba's copy
 *     of the race code reads its own, not Barlow's.
 *   - The Giant Clank pads (Dobbo's, Damosel's) and Maktar's portal to the Jamming Array: their
 *     notice (giant_clank_pad_update, portal_update) ends with ": X", the reward of the
 *     place the challenge beyond them is, as the item randomizer's RAC1 Giant Clank has it; so do
 *     the prompts of Dobbo's Facility Terminal (UpdateDobboPaidOfferNpc, its price's two) and of
 *     Notak's worker bots' door (coin_gated_door_update: pay them, they open it, and their scene
 *     gives Notak: Worker Bots), of Smolg's telescreen transmission seller (Smolg: Mutant
 *     Crab, whose place the purchase is), and of the NPCs who sell or trade an item: Joba's Shady Salesman
 *     (UpdateJobaPurchaseController), Damosel's Hypnotist (UpdatePartsPurchaseNpc), Aranos Prison's
 *     plumber (item_seller_update) and Todano's Qwark Statuette trader (UpdateTodanoItemTradeNpc).
 *   - The arenas' challenge menus (Maktar's, Joba's): while one is on screen (its footer asked), a
 *     challenge's title that names the item its place gives names the reward there instead.
 *
 * An item's name is the game's own (its record's text, in the disc's language); another reward's is
 * r2_reward_name's. A text of the mod's is written into one of the port's eight text slots (ids
 * 0x7F10 to 0x7F17, 96 bytes with the ending 0: Text_ById itself gives their addresses), in turn.
 */

static int32_t (*s_text_original)(int32_t id);
static int32_t (*s_text_game)(int32_t id); /* Text_ById by its name, for the port's slots */
static int s_text_slot;
static int s_challenge_case = -1; /* the spaceship challenge whose title was asked last (0..3) */
static int s_won_place = -1;      /* its place, when it was still to be had then (its results name it) */
static int s_won_level = -1;      /* the level s_won_place was picked on */

#define TEXT_SLOT 0x7F10
#define TEXT_SLOTS 8
#define TEXT_BYTES 96
#define RECORD_NAME 0x08 /* a weapon record's name, i32 text id */
#define RECORD_DESC 0x46 /* and its description, i16 */

/* Text_ById's names, and the spaceship menus' texts, on each disc: each planet's four challenges'
 * titles (the menu's cases in order) and the reward line ("Reward: %d", the same on the three). */
static const struct {
    const char* version;
    const char* text_fn;
    int reward_line;
    int titles[3][4]; /* Feltzin, Hrugis Cloud, Gorn */
    int race_reward;      /* the race menus' "Reward:" (race_draw_results_panel) */
    uint32_t race_index;  /* g_selected_race_index, Barlow's */
    int clank[3];         /* the Giant Clank pads' notices: Dobbo's, Damosel's, the help one */
    int portal[2];        /* Maktar's portal to the Jamming Array: its two notices */
    int terminal[2];      /* Dobbo's Facility Terminal: its prompts (too few bolts, enough) */
    int bots[2];          /* Notak's worker bots' door: its prompts (too few bolts, enough) */
    int shady[2];         /* Joba's Shady Salesman (the Levitator): his prompts */
    int hypnotist[3];     /* Damosel's Hypnotist (the Hypnomatic): his prompts */
    int plumber[2];       /* Aranos Prison's plumber (the Qwark Statuette): his prompts */
    int trader[2];        /* Todano's trader (the Armor Magnetizer): without the statuette, with it */
    int arena_footer;     /* the arenas' challenge menus' footer, on screen with them */
    int won_line;         /* the spaceship challenges' results: "You won %d bolts." */
    int story_text[3];    /* each planet's first challenge's description: its menu draws no reward
                           * line before the first win, so the reward goes after this */
    int arena_won[3];     /* the arenas' "You have earned" screens: the Electrolyzer (Maktar), the
                           * Gravity Boots and the Infiltrator (Joba) */
    int telescreen[2];    /* Smolg's telescreen transmission seller: his prompts (too few bolts, enough) */
    int mystic[2];        /* Grelbin's Mystic (a Hypnomatic Part for 16 moonstones): his prompts */
    uint32_t race_index_joba; /* Joba's copy of g_selected_race_index */
    uint32_t arena_times[2];      /* the arena menus' "%s %d" (the times won): Maktar, Joba */
    uint32_t arena_glyphs[2];     /* the arena levels' medium font (each glyph's advance: its 4th byte) */
} k_text_discs[] = {
    {"ntsc", "func_00288FB8", 0x2FE0,
     {{0x2FD6, 0x2FD8, 0x2FD7, 0x2FDA}, {0x2FE2, 0x2FE3, 0x2FE5, 0x2FE6}, {0x2FF4, 0x2FF5, 0x2FF6, 0x2FF7}},
     0x2F7D, 0x001B0904u, {0x27C6, 0x27ED, 0x27B4}, {0x27B0, 0x27CD}, {0x27D1, 0x27D2}, {0x27CE, 0x27CF},
     {0x27BB, 0x27BC}, {0x27D9, 0x27DA, 0x27DB}, {0x27D5, 0x27D6}, {0x27D3, 0x27D4}, 0x2F3F, 0x2FC6, {0x2FDB, 0x2FE7, 0x2FEF}, {0x2F46, 0x2F96, 0x2F97}, {0x27D7, 0x27D8}, {0x27DE, 0x27DF}, 0x001B0894u,
     {0x001B1328u, 0x001B16E8u}, {0x0028ED30u, 0x002A3E70u}},
    {"pal", "func_002898E8", 0xF04,
     {{0xEFA, 0xEFC, 0xEFB, 0xEFE}, {0xF06, 0xF07, 0xF09, 0xF0A}, {0xF18, 0xF19, 0xF1A, 0xF1B}},
     0xEA2, 0x001B0934u, {0x1318, 0x133F, 0x1306}, {0x1302, 0x131F}, {0x1323, 0x1324}, {0x1320, 0x1321},
     {0x130D, 0x130E}, {0x132B, 0x132C, 0x132D}, {0x1327, 0x1328}, {0x1325, 0x1326}, 0xE64, 0xEEB, {0xEFF, 0xF0B, 0xF13}, {0xE6B, 0xEBB, 0xEBC}, {0x1329, 0x132A}, {0x1330, 0x1331}, 0x001B08C4u,
     {0x001B1398u, 0x001B1788u}, {0x0028EB30u, 0x002A3CF0u}},
    {"ntsc2", "func_002899F8", 0x2E76,
     {{0x2E6C, 0x2E6E, 0x2E6D, 0x2E70}, {0x2E78, 0x2E79, 0x2E7B, 0x2E7C}, {0x2E8A, 0x2E8B, 0x2E8C, 0x2E8D}},
     0x2E13, 0x001B08B4u, {0x1318, 0x133F, 0x1306}, {0x1302, 0x131F}, {0x1323, 0x1324}, {0x1320, 0x1321},
     {0x130D, 0x130E}, {0x132B, 0x132C, 0x132D}, {0x1327, 0x1328}, {0x1325, 0x1326}, 0x2DD5, 0x2E5C, {0x2E71, 0x2E7D, 0x2E85}, {0x2DDC, 0x2E2C, 0x2E2D}, {0x1329, 0x132A}, {0x1330, 0x1331}, 0x001B0844u,
     {0x001B1328u, 0x001B1708u}, {0x0028EDB0u, 0x002A3F70u}},
};
static int s_text_disc = -1;
static uint32_t s_text_frame;       /* the ticks (text_tick) */
static uint32_t s_arena_seen = ~0u; /* the tick an arena's challenge menu was last on screen */

/* The race menu's two formats, at the same distance after the level's race index on every disc: the
 * word with the bolts ("%s %d %s") and with a prize of no bolts ("%s ?"). */
static const uint32_t k_race_formats[2] = {0x3Cu, 0x4Cu};
static uint32_t s_race_cut[2]; /* each cut after its "%s" (its space a NUL), or 0: a race menu's, or
                                * an arena menu's (arena_times) */
static int s_race_cut_level = -1;
static int s_arena_cut; /* the cut is an arena menu's: back at the next text, not the next tick */

/* A menu's "Prize:" line at most, its word included: the space it has beside the word, and the menus
 * make it in 64 bytes of their own. */
#define PRIZE_LINE 38

/* The arenas' menus (Extra Arena Challenge Locations): a challenge whose place is to be had names its
 * reward in the box of the times won, which the menu draws only for a challenge won. On every disc the
 * menu fetches "Prize:" (the footer's id + 5) and the bolts' word, asks the challenge's prize
 * (rac2.arena.prize), makes and draws that line, reads the win count, then, unless it is 0, fetches
 * "Times won" (the footer's id - 1), reads the count again and makes "%s %d" of the two. So a count
 * of 0 is 1 from the prize's asking to that fetch, and the format is cut to the word, the reward, for
 * the line. The prize is asked at a win too, where the count is the game's to add to: only one asked
 * right after those two texts is the menu's. Each challenge's win count is a byte of the story's, by
 * its index in the menu (arena_get_challenge_save_index, Maktar's; arena_get_challenge_flag_index,
 * Joba's): an R2K_ARENA place's key. */
static const uint8_t k_arena_flags_maktar[14] = {49, 52, 50, 51, 53, 54, 55, 56, 145, 57, 58, 59, 146, 147};
static const uint8_t k_arena_flags_joba[13] = {61, 62, 63, 64, 65, 66, 67, 68, 71, 69, 70, 72, 75};
static int32_t (*s_arena_prize)(int32_t challenge);
static int s_arena_words;            /* the menu's texts just fetched: "Prize:" (1), then the bolts' word (2) */
static int s_arena_box = -1;         /* the place the times won's box is to name next */
static uint32_t s_arena_win;         /* the win count made 1 until then, or 0 */
static int s_box_place = -1;         /* the place it named last, on tick s_box_seen, since s_box_since */
static uint32_t s_box_seen, s_box_since;

/* The times won's box: its text begins at x 275, and has this much width. A longer reward scrolls: it
 * waits BOX_HOLD ticks, goes a letter each BOX_STEP, waits at its end and begins again. */
#define BOX_WIDTH 150
#define BOX_HOLD 75u
#define BOX_STEP 10u

/* The win count made 1 for the menu, back at 0. */
static void arena_win_back(void) {
    if (s_arena_win != 0 && *byte_at(s_arena_win) == 1) {
        *byte_at(s_arena_win) = 0;
    }
    s_arena_win = 0;
}

/* The menu's formats back, as the game has them. */
static void race_uncut(void) {
    s_arena_cut = 0;
    for (int k = 0; k < 2; ++k) {
        if (s_race_cut[k] != 0 && s_level == s_race_cut_level) {
            char* f = (char*)OPENRAC_G(s_api, s_race_cut[k]);

            if (memcmp(f, "%s", 3) == 0) {
                f[2] = ' ';
            }
        }

        s_race_cut[k] = 0;
    }
}

/* The menu's two formats, each cut to its "%s" while the line is drawn (race_uncut). */
static void race_cut(uint32_t first, uint32_t second) {
    race_uncut();
    s_race_cut_level = s_level;

    for (int k = 0; k < 2; ++k) {
        const uint32_t at = s_api->relocate_level_data(s_level, k == 0 ? first : second);
        char* f = (char*)OPENRAC_G(s_api, at);

        if (memcmp(f, "%s ", 3) == 0) {
            f[2] = '\0';
            s_race_cut[k] = at;
        }
    }
}

static void text_tick(void) {
    ++s_text_frame;
    race_uncut();
    s_arena_box = -1;
    s_arena_words = 0;
    arena_win_back();
}

/* An id among n. */
static int text_among(int32_t id, const int* ids, int n) {
    for (int k = 0; k < n; ++k) {
        if (ids[k] == id) {
            return 1;
        }
    }
    return 0;
}

/* The game's text of an id, or null. */
static const char* text_game(int32_t id) {
    const int32_t at = s_text_original != NULL ? s_text_original(id) : 0;
    return at != 0 ? (const char*)OPENRAC_G(s_api, (uint32_t)at) : NULL;
}

/* A text of the mod's, in the next of the port's slots: its game address (0 for none). */
static int32_t text_put(const char* text) {
    if (s_text_game == NULL) {
        return 0;
    }
    const int32_t at = s_text_game(TEXT_SLOT + s_text_slot);
    s_text_slot = (s_text_slot + 1) % TEXT_SLOTS;
    if (at == 0) {
        return 0;
    }
    snprintf((char*)OPENRAC_G(s_api, (uint32_t)at), TEXT_BYTES, "%s", text);
    return at;
}

/* A text of the mod's longer than a slot, in `slots` of them side by side: the port keeps its slots
 * in one block (host/options.c), which this checks by their addresses; where they are not, one
 * slot's. */
static int32_t text_put_wide(const char* text, int slots) {
    if (s_text_game == NULL) {
        return 0;
    }
    if (s_text_slot + slots > TEXT_SLOTS) {
        s_text_slot = 0;
    }
    const int32_t at = s_text_game(TEXT_SLOT + s_text_slot);
    for (int k = 1; k < slots; ++k) {
        if (at == 0 || (uint32_t)s_text_game(TEXT_SLOT + s_text_slot + k) != (uint32_t)at + (uint32_t)k * TEXT_BYTES) {
            return text_put(text);
        }
    }
    s_text_slot = (s_text_slot + slots) % TEXT_SLOTS;
    snprintf((char*)OPENRAC_G(s_api, (uint32_t)at), (size_t)slots * TEXT_BYTES, "%s", text);
    return at;
}

static int32_t text_put_long(const char* text) {
    return text_put_wide(text, 2);
}

/* The spaceship challenges' menus draw their texts in a box with the level's own word wrap
 * (FontPrintWrapped: Feltzin's func_L05_00302CE8, Hrugis Cloud's 0x3051E8, Gorn's 0x3032E8), 280
 * wide from x 117. It has no line break: a word that does not fit goes to the next line, and a
 * space or control byte met past the box's right edge breaks the line (the control byte dropped,
 * the space drawn on the new one). So a line of its own is the one before it filled with spaces,
 * then 0x01. The advances are the level's glyph table's (each glyph's 4th byte), known on NTSC;
 * elsewhere the line follows a space. */
#define BOX_LEFT 117
#define BOX_RIGHT (117 + 280)

static const uint8_t* box_glyphs(void) {
    if (s_text_disc < 0 || strcmp(k_text_discs[s_text_disc].version, "ntsc") != 0) {
        return NULL;
    }
    const uint32_t at = s_level == 5 ? 0x002A2DB0u : s_level == 10 ? 0x002A5230u : s_level == 15 ? 0x002A1330u : 0;
    if (at == 0 || s_api->relocate_level_data == NULL) {
        return NULL;
    }
    const uint8_t* glyphs = (const uint8_t*)OPENRAC_G(s_api, s_api->relocate_level_data(s_level, at));
    const int space = (int8_t)glyphs[0x20 * 4 + 3];
    return space > 0 && space <= 40 && (int8_t)glyphs['R' * 4 + 3] > 0 ? glyphs : NULL;
}

/* The x after `text` in the box, as the wrap lays it out, and its line (from 0) in `*line`. */
static int box_end(const uint8_t* glyphs, const char* text, int* line) {
    const size_t n = strlen(text);
    int x = BOX_LEFT;
    *line = 0;
    size_t i = 0;
    while (i < n) {
        const uint8_t c = (uint8_t)text[i];
        if (c == 0x20 || c < 0x10) {
            if (x > BOX_RIGHT) {
                x = BOX_LEFT;
                ++*line;
                i += c < 0x10; /* a control byte is dropped; a space is drawn on the new line */
                continue;
            }
        } else {
            int end = x;
            for (size_t j = i; j < n; ++j) {
                const uint8_t d = (uint8_t)text[j];
                if (j > i && (d == 0x20 || d < 0x10)) {
                    break;
                }
                end += (int8_t)glyphs[d * 4 + 3];
            }
            if (end > BOX_RIGHT && x != BOX_LEFT) {
                x = BOX_LEFT; /* the word goes to the next line */
                ++*line;
                continue;
            }
        }
        if (c < 8 || c >= 16) { /* 8 to 15 change the colour */
            x += (int8_t)glyphs[c * 4 + 3];
        }
        ++i;
    }
    return x;
}

/* The spaces that take the box's line from `x` past its right edge (a space past it would break
 * the line itself, and be drawn on the next). */
static size_t box_pad(const uint8_t* glyphs, int x) {
    const int space = (int8_t)glyphs[0x20 * 4 + 3];
    size_t pad = 0;
    while (x + (int)pad * space <= BOX_RIGHT) {
        ++pad;
    }
    return pad;
}

/* `text`, then `next` on a line of its own in the challenge box (or after a space), into `out`. */
static void box_lines(char* out, size_t size, const char* text, const char* next) {
    const uint8_t* glyphs = box_glyphs();
    if (glyphs != NULL) {
        int line;
        const size_t pad = box_pad(glyphs, box_end(glyphs, text, &line));
        const size_t len = strlen(text);
        if (len + pad + 1 + strlen(next) < size) {
            memcpy(out, text, len);
            memset(out + len, ' ', pad);
            out[len + pad] = 0x01;
            strcpy(out + len + pad + 1, next);
            return;
        }
    }
    snprintf(out, size, "%s %s", text, next);
}

/* The race's menu (NTSC): its description's ids (Feltzin's, Hrugis Cloud's, Gorn's). The reward
 * line is drawn 111 below the description's top, its 7th line (16 each), at the box's bottom: a
 * second line ("All Rings: X") fell out of the box. So both go in the description, ending on its
 * line 7 (from 0), and the reward line is empty. The race won and its platinum bolt not, the reward
 * line is the game's own (its bolts), and "All Rings: X" ends the description on the line above it. */
static const int k_race_text_ntsc[3] = {0x2FDF, 0x2FEB, 0x2FF2};
#define RACE_SLOTS 4
#define RACE_LAST_LINE 7

/* `out` (of `*len`, its x `*x` on line `*line`) and `next` from the box's line `target`, a line of
 * its own; 0 when that does not fit. */
static int race_add(const uint8_t* glyphs, char* out, size_t size, size_t* len, int* x, int* line,
                    const char* next, int target) {
    while (*line < target) { /* the line filled, then 0x01: the next one */
        const size_t pad = box_pad(glyphs, *x);
        if (*len + pad + 2 > size) {
            return 0;
        }
        memset(out + *len, ' ', pad);
        out[*len + pad] = 0x01;
        *len += pad + 1;
        out[*len] = '\0';
        *x = BOX_LEFT;
        ++*line;
    }
    const size_t more = strlen(next);
    if (*line != target || *len + more + 1 > size) {
        return 0;
    }
    memcpy(out + *len, next, more + 1);
    *len += more;
    *x = box_end(glyphs, out, line);
    return 1;
}

/* `text` (the race's description), then `reward` and `rings` each from a line of its own, the last
 * ending on the box's line 7, into `out`: the reward from line 6, or higher when a name takes two
 * lines; 0 when they do not fit (no glyphs, a longer description, or more than the slots hold).
 * `reward` NULL: `rings` alone, ending on line 6 (the game's reward line is drawn as line 7). */
static int race_lines(char* out, size_t size, const char* text, const char* reward, const char* rings) {
    const uint8_t* glyphs = box_glyphs();
    const size_t start = strlen(text);
    const int last = reward != NULL ? RACE_LAST_LINE : RACE_LAST_LINE - 1;
    if (glyphs == NULL || start + 1 > size) {
        return 0;
    }
    for (int first = RACE_LAST_LINE - 1; first > 0; --first) { /* the first line put */
        size_t len = start;
        int line;
        memcpy(out, text, start + 1);
        int x = box_end(glyphs, out, &line);
        if (line >= first) {
            return 0;
        }
        if ((reward == NULL || race_add(glyphs, out, size, &len, &x, &line, reward, first))
            && race_add(glyphs, out, size, &len, &x, &line, rings, reward != NULL ? line + 1 : first)) {
            if (line <= last) {
                return line == last;
            }
        } else {
            return 0;
        }
    }
    return 0;
}

/* An item's weapon record's text (its name, or its description), 0 for none. */
static int32_t item_text_id(int item, int field) {
    if (item < 0 || item >= R2_ITEM_COUNT) {
        return 0;
    }
    const int32_t at = (int32_t)*byte_at(s_disc->subid + (uint32_t)item) * 0xE0;
    if (field == RECORD_NAME) {
        int32_t id;
        memcpy(&id, field_at(s_disc->weapon_table, at + RECORD_NAME), 4);
        return id;
    }
    int16_t id;
    memcpy(&id, field_at(s_disc->weapon_table, at + RECORD_DESC), 2);
    return id;
}

/* A reward's name, in the game's words when it is an item. */
static void reward_text(r2_reward r, char* out, size_t size) {
    if (r.kind == R2R_ITEM) {
        const int32_t id = item_text_id(r.value, RECORD_NAME);
        const char* name = id > 0 ? text_game(id) : NULL;
        if (name != NULL && *name) {
            snprintf(out, size, "%s", name);
            return;
        }
    }
    r2_reward_name(r, out, size);
}

/* Whether place i's reward is to be named: shuffled, not had yet. */
static int text_place(int i) {
    return i >= 0 && (size_t)i < r2_location_count && s_plan.shuffled[i] && !had(i);
}

/* `text` with every `from` in it as `to`, into out; 0 when it holds none. */
static int text_swap(const char* text, const char* from, const char* to, char* out, size_t size) {
    const size_t n = strlen(from);
    if (n == 0 || strstr(text, from) == NULL) {
        return 0;
    }
    size_t k = 0;
    for (const char* p = text; *p && k + 1 < size;) {
        if (strncmp(p, from, n) == 0) {
            for (const char* q = to; *q && k + 1 < size; ++q) {
                out[k++] = *q;
            }
            p += n;
        } else {
            out[k++] = *p++;
        }
    }
    out[k] = 0;
    return 1;
}

/* The vendor's row under the cursor, a slot of this seed not bought: its place, else -1. */
static int text_vendor_place(void) {
    if (!(s_plan.settings.rac2 & (R2O_MEGACORP | R2O_GADGETRON))
        || (int32_t)get32(s_disc->screen) != VENDOR_SCREEN || field32(s_disc->vendor, VENDOR_KIND) != 0) {
        return -1;
    }
    const int gadgetron = field32(s_disc->vendor, VENDOR_GADGETRON) != 0;
    const int cursor = (int)field32(s_disc->vendor, VENDOR_CURSOR);
    const int count = (int)field32(s_disc->vendor, VENDOR_COUNT);
    if (cursor < 0 || cursor >= count || count > VENDOR_MAX) {
        return -1;
    }
    int32_t e[6];
    memcpy(e, field_at(s_disc->vendor, (int32_t)(VENDOR_LIST + (uint32_t)cursor * VENDOR_ENTRY)), sizeof e);
    if (e[1] != 0 || e[5] != 0 || e[0] <= 0 || e[0] >= R2_ITEM_COUNT) {
        return -1; /* ammunition, or an upgrade */
    }
    const int i = s_location_of[e[0]];
    return vendor_slot(i, gadgetron) && text_place(i) ? i : -1;
}

/* The place of a kind and key whose reward is to be named, else -1. */
static int text_place_of(int kind, int key) {
    for (size_t i = 0; i < r2_location_count; ++i) {
        if (r2_locations[i].kind == kind && r2_locations[i].key == key) {
            return text_place((int)i) ? (int)i : -1;
        }
    }
    return -1;
}

/* A reward's name inside a sentence: "a Platinum Bolt", an item's as it is. */
static void reward_in_sentence(r2_reward r, char* out, size_t size) {
    reward_text(r, out, size);
    if (r.kind != R2R_ITEM && (strncmp(out, "A ", 2) == 0 || strncmp(out, "An ", 3) == 0)) {
        out[0] = 'a';
    }
}

/* The notice bar is one line that does not wrap, and holds some 54 letters: "Sabotage the
 * Thugs-4-Less Jamming Array: A Platinum Bolt" ran off its edge. "notice: reward" into out, at most
 * TEXT_BAR letters: the notice without its "Thugs-4-Less " when that is too long ("Sabotage the
 * Jamming Array: A Platinum Bolt"), else cut at a word to fit; the reward is never cut but to the bar. */
#define TEXT_BAR 48
static void text_notice_reward(const char* text, const char* name, char* out, size_t size) {
    char notice[TEXT_BYTES];
    snprintf(notice, sizeof notice, "%s", text);
    const size_t named = strlen(name);
    if (strlen(notice) + 2 + named > TEXT_BAR) {
        char shorter[TEXT_BYTES];
        if (text_swap(notice, "Thugs-4-Less ", "", shorter, sizeof shorter)) {
            snprintf(notice, sizeof notice, "%s", shorter);
        }
    }
    if (strlen(notice) + 2 + named > TEXT_BAR) {
        const size_t room = named + 2 < TEXT_BAR ? TEXT_BAR - 2 - named : 0;
        size_t cut = 0;
        for (size_t k = 0; k < room && notice[k]; ++k) {
            if (notice[k] == ' ' && k > 0) {
                cut = k;
            }
        }
        while (cut > 0 && strchr(" ,.:;-", notice[cut - 1]) != NULL) {
            --cut;
        }
        if (cut < 8) { /* no room for a notice worth reading: the reward alone */
            snprintf(out, size, "%.*s", TEXT_BAR, name);
            return;
        }
        notice[cut] = '\0';
    }
    snprintf(out, size, "%s: %s", notice, name);
}

/* A notice of the game's with ": X" after it, place i's reward. */
static int32_t text_with_reward(int32_t id, int i) {
    const char* text = text_game(id);
    if (text == NULL) {
        return 0;
    }
    char name[TEXT_BYTES], out[TEXT_BYTES];
    // Grelbin's Mystic trades moonstones "for the \x0cHypnomatic\x08 part": the reward in its place, in
    // colour ("You need 16 \x0cMoonstones\x08 for \x0ca Platinum Bolt\x08.").
    if (text_among(id, k_text_discs[s_text_disc].mystic, 2)) {
        char coloured[TEXT_BYTES];
        reward_in_sentence(s_plan.reward[i], name, sizeof name);
        snprintf(coloured, sizeof coloured, "\x0c%s\x08", name);
        if (text_swap(text, "the \x0cHypnomatic\x08 part", coloured, out, sizeof out)
            || text_swap(text, "\x0cHypnomatic\x08 part", coloured, out, sizeof out)) {
            return text_put(out);
        }
    }
    // A prompt that names the item it sells in colour ("Buy \x0cLevitator\x08 for %d bolts") names
    // the reward there instead: the prompt's bar is one line, and the reward after it ran off its
    // edge. The Hypnotist's count of parts ("You need %d more \x0cHypnomatic\x08 parts.") says what
    // the parts are for: "You need %d more parts for \x0cSheepinator\x08.", which fits the bar.
    const char* open = strchr(text, '\x0c');
    const char* close = open != NULL ? strchr(open, '\x08') : NULL;
    if (close != NULL && id == k_text_discs[s_text_disc].hypnotist[0]) {
        reward_in_sentence(s_plan.reward[i], name, sizeof name);
        snprintf(out, sizeof out, "%.*sparts for \x0c%s\x08.", (int)(open - text), text, name);
        return text_put(out);
    }
    if (close != NULL) {
        reward_in_sentence(s_plan.reward[i], name, sizeof name);
        snprintf(out, sizeof out, "%.*s%s%s", (int)(open - text + 1), text, name, close);
        return text_put(out);
    }
    // Notak's worker bots sell "transmission", Smolg's seller "telescreen transmission" (the
    // coordinates) and Aranos Prison's plumber the "Captain Qwark action figure": the reward in its
    // place ("Buy Sheepinator for %d bolts.", "You need %d bolts for a Platinum Bolt.").
    const int* bots = k_text_discs[s_text_disc].bots;
    if (id == bots[0] || id == bots[1] || text_among(id, k_text_discs[s_text_disc].telescreen, 2)
        || text_among(id, k_text_discs[s_text_disc].plumber, 2)) {
        reward_in_sentence(s_plan.reward[i], name, sizeof name);
        if (text_swap(text, "\x01 the Captain Qwark action figure", name, out, sizeof out)
            || text_swap(text, "Captain Qwark action figure", name, out, sizeof out)
            || text_swap(text, "telescreen transmission", name, out, sizeof out)
            || text_swap(text, "the transmission", name, out, sizeof out)
            || text_swap(text, "transmission", name, out, sizeof out)) {
            return text_put(out);
        }
    }
    // Else the reward after it, short ("Fight Thug Leader on Lunar City: Hypnomatic"): the bar is one
    // line (the game's \x01 there is no line break, nor does it wrap), and " - Reward: " ran a long
    // notice and its reward off its edge.
    reward_text(s_plan.reward[i], name, sizeof name);
    text_notice_reward(text, name, out, sizeof out);
    return text_put(out);
}

/* The coordinates each planet's first spaceship challenge (the story's) gives (locations2.inc); its
 * results say so with the game's "Downloaded coordinates for:" text, id 0x11EF + the level on all
 * three discs. */
static const int k_story_coords[3] = {6, 12, 16};
#define TEXT_COORDS_DOWNLOADED 0x11EF
/* Its last planet's (the notice's table, g_snd_indexed_table, has the planets 1..20). */
#define TEXT_COORDS_LAST (TEXT_COORDS_DOWNLOADED + 20)

/* The spaceship challenge place of the menu's case on this planet, else -1. */
static int text_challenge_place(int menu_case) {
    const int planet = s_level == 5 ? 0 : s_level == 10 ? 1 : s_level == 15 ? 2 : -1;
    if (planet < 0 || menu_case < 0 || menu_case > 3) {
        return -1;
    }
    if (menu_case == 0) {
        /* the first is the story's mission: its place gives the next planet's coordinates */
        return text_place_of(R2K_COORD, k_story_coords[planet]);
    }
    const int key = planet * 3 + menu_case - 1;
    for (size_t i = 0; i < r2_location_count; ++i) {
        if (r2_locations[i].kind == R2K_CHALLENGE && r2_locations[i].key == key) {
            return text_place((int)i) ? (int)i : -1;
        }
    }
    return -1;
}

#define PLATINUM_BOLT_CLASS 0x46E
#define PLATINUM_REACH 4.0f /* the game's pickup: within 3 units across (or the hero put on it) */

/* The platinum bolt the hero is picking up: the game asks its "You got a Platinum Bolt!" (and
 * copies it into its message box) just before it turns the bolt's record on (platinum_bolt_update),
 * so no record says yet. The live platinum bolt nearest the hero, its record its vars' first word
 * (of this level's four): its place, shuffled and not had; else -1. */
static int bolt_touched(void) {
    const bn_disc* disc = bn_disc_of(s_api->version);
    uint32_t first = 0, count = 0;
    openrac_pose pose;
    memset(&pose, 0, sizeof pose);
    pose.size = sizeof pose;
    if (disc == NULL || s_api->hero_pose == NULL || s_api->hero_pose(&pose) != OPENRAC_HOOK_OK
        || !bn_mobys(s_api->memory, s_api->relocate_data(disc->moby_table), &first, &count)) {
        return -1;
    }
    float best = PLATINUM_REACH * PLATINUM_REACH;
    int key = -1;
    for (uint32_t m = 0; m < count; ++m) {
        const uint32_t moby = first + m * BN_MOBY_SIZE;
        if (bn_class(s_api->memory, moby) != PLATINUM_BOLT_CLASS || s_api->memory[moby + BN_MOBY_STATE] >= 0x7F) {
            continue;
        }
        float at[3];
        memcpy(at, s_api->memory + moby + 0x10u, sizeof at);
        const float dx = at[0] - pose.position[0], dy = at[1] - pose.position[1];
        const uint32_t vars = bn_u32(s_api->memory, moby + BN_MOBY_PVARS);
        if (dx * dx + dy * dy >= best || vars == 0 || vars > BN_RAM - 4u) {
            continue;
        }
        const int32_t index = (int32_t)bn_u32(s_api->memory, vars);
        if (index >= 0 && index < 4) {
            best = dx * dx + dy * dy;
            key = s_level * 4 + index;
        }
    }
    for (size_t i = 0; key >= 0 && i < r2_location_count; ++i) {
        if (r2_locations[i].kind == R2K_PLATINUM && r2_locations[i].level == s_level
            && r2_locations[i].key == key && s_plan.shuffled[i] && !had((int)i)) {
            return (int)i;
        }
    }
    return -1;
}

/* A platinum bolt's or boost's place on this level whose record the game has just turned on (the
 * tick that counts it, records_tick, not run yet); a platinum bolt's not turned on yet, the one the
 * hero touches. */
static int got_now(int kind) {
    for (size_t i = 0; i < r2_location_count; ++i) {
        if (r2_locations[i].kind == kind && r2_locations[i].level == s_level && s_plan.shuffled[i]
            && !s_known[i] && had((int)i)) {
            return (int)i;
        }
    }
    return kind == R2K_PLATINUM ? bolt_touched() : -1;
}

/* The place a "You got ..." text of the game's is for, on this level, shuffled; else -1. The
 * thing got is the text's words after "You got" (an article, then the name, in colour or not): a
 * platinum bolt or a boost is the one just picked up here (else the one last had), a part this
 * level's, an item its own place. */
static int got_place(const char* text) {
    if (strncmp(text, "You got ", 8) != 0) {
        return -1;
    }
    char plain[TEXT_BYTES];
    size_t n = 0;
    for (const char* p = text + 8; *p && n + 1 < sizeof plain; ++p) {
        if (*p != '\x0c' && *p != '\x08') {
            plain[n++] = *p;
        }
    }
    plain[n] = 0;
    if (n > 0 && plain[n - 1] == '!') {
        plain[--n] = 0;
    }
    const char* what = plain;
    if (strncmp(what, "the ", 4) == 0) {
        what += 4;
    } else if (strncmp(what, "an ", 3) == 0) {
        what += 3;
    } else if (strncmp(what, "a ", 2) == 0) {
        what += 2;
    }
    int i = -1;
    if (strcmp(what, "Platinum Bolt") == 0) {
        i = got_now(R2K_PLATINUM);
        i = i >= 0 ? i : s_got_last[0];
    } else if (strcmp(what, "Nanoboost") == 0) {
        i = got_now(R2K_NANOTECH);
        i = i >= 0 ? i : s_got_last[1];
    } else if (strcmp(what, "Hypnomatic Part") == 0) {
        for (int k = 0; k < R2_PART_COUNT; ++k) {
            if (s_part_of[k] >= 0 && r2_locations[s_part_of[k]].level == s_level) {
                i = s_part_of[k];
            }
        }
    } else {
        for (int item = 1; item < R2_ITEM_COUNT && i < 0; ++item) {
            const int32_t at = item_text_id(item, RECORD_NAME);
            const char* own = at > 0 ? text_game(at) : NULL;
            if (own != NULL && strcmp(own, what) == 0) {
                i = s_location_of[item];
            }
        }
    }
    if (i < 0 || !s_plan.shuffled[i] || r2_locations[i].level != s_level) {
        return -1;
    }
    return i;
}

/* Place i's reward got, in the game's words: coordinates as its own notice says them ("Downloading
 * coordinates to Yeedil", TEXT_COORDS_DOWNLOADED + the planet, which the game has for the planets
 * up to TEXT_COORDS_LAST's), a wrench upgrade as the wrench sellers' message ("Your wrench has been
 * upgraded!"), anything else as "You got the \x0cDynamo\x08!". */
static int32_t text_got(int i) {
    char name[TEXT_BYTES], out[TEXT_BYTES];
    const r2_reward r = s_plan.reward[i];
    if (r.kind == R2R_COORD && r.value > 0 && TEXT_COORDS_DOWNLOADED + r.value <= TEXT_COORDS_LAST) {
        return s_text_original(TEXT_COORDS_DOWNLOADED + r.value);
    }
    if (r.kind == R2R_WRENCH) {
        return text_put("Your wrench has been upgraded!"); /* the game's own words for it (Tabora's) */
    }
    reward_in_sentence(r, name, sizeof name);
    snprintf(out, sizeof out, "You got %s\x0c%s\x08!", r.kind == R2R_ITEM ? "the " : "", name);
    return text_put(out);
}

/* "<word> <name>" for a "Prize:" line, a name too long for it cut short with "...". */
static void prize_line(const char* word, const char* name, char* out, size_t size) {
    const int n = snprintf(out, size, "%s %s", word, name);
    if (n > PRIZE_LINE && size > PRIZE_LINE) {
        memcpy(out + PRIZE_LINE - 3, "...", 4);
    }
}

/* Challenge c's place, by its index in the arena's menu, while it is to be had; else -1. */
static int arena_place(int c) {
    const int maktar = s_level == R2_MAKTAR;

    return (maktar || s_level == R2_JOBA) && c >= 0 && c < (maktar ? 14 : 13)
               ? text_place_of(R2K_ARENA, maktar ? k_arena_flags_maktar[c] : k_arena_flags_joba[c])
               : -1;
}

static int box_advance(const uint8_t* glyphs, char c) {
    return glyphs != NULL ? (int8_t)glyphs[(uint8_t)c * 4 + 3] : 9;
}

/* As much of `name` as the times won's box has room for, `ticks` after it came up. */
static void box_scroll(const char* name, uint32_t ticks, char* out, size_t size) {
    const uint8_t* glyphs = NULL;
    if (s_text_disc >= 0 && s_api->relocate_level_data != NULL) {
        const uint32_t at = k_text_discs[s_text_disc].arena_glyphs[s_level == R2_MAKTAR ? 0 : 1];
        glyphs = (const uint8_t*)OPENRAC_G(s_api, s_api->relocate_level_data(s_level, at));
        if (box_advance(glyphs, ' ') <= 0 || box_advance(glyphs, 'R') <= 0) {
            glyphs = NULL;
        }
    }
    size_t last = strlen(name); /* the first letter shown at the end */
    for (int width = 0; last > 0 && (width += box_advance(glyphs, name[last - 1])) <= BOX_WIDTH;) {
        --last;
    }
    size_t from = 0;
    if (last > 0) {
        const uint32_t t = ticks % (2u * BOX_HOLD + (uint32_t)last * BOX_STEP);
        from = t < BOX_HOLD ? 0 : (t - BOX_HOLD) / BOX_STEP + 1u;
        from = from < last ? from : last;
    }
    size_t n = 0;
    for (int width = 0; name[from + n] != '\0' && n + 1 < size
                        && (width += box_advance(glyphs, name[from + n])) <= BOX_WIDTH;) {
        out[n] = name[from + n];
        ++n;
    }
    out[n] = '\0';
}

/* rac2.arena.prize: asked by the menu for challenge c, its reward named in the times won's box next. */
static int32_t arena_prize_hook(int32_t c) {
    const int32_t bolts = s_arena_prize(c);
    const int menu = s_arena_words == 2;

    s_arena_words = 0;
    if (menu && s_text_disc >= 0 && s_api->relocate_level_data != NULL && rando_on()
        && (s_plan.settings.rac2 & R2O_ARENAS)) {
        const int i = arena_place(c);
        if (i >= 0) {
            const uint32_t count = s_disc->progress + (uint32_t)r2_locations[i].key;
            s_arena_box = i;
            if (*byte_at(count) == 0) {
                *byte_at(count) = 1;
                s_arena_win = count;
            }
        }
    }
    return bolts;
}

static int32_t text_hook(int32_t id) {
    const int box = s_arena_box;
    s_arena_box = -1;
    arena_win_back();
    s_arena_words = s_text_disc >= 0 && id == k_text_discs[s_text_disc].arena_footer + 5 ? 1
                    : s_arena_words == 1                                               ? 2
                                                                                        : 0;
    if (s_arena_cut) { /* the arena's box is made. The race menu fetches its bolts' word before it
                        * makes its line, so its cut stays. */
        race_uncut();
    }
    if (!rando_on() || (id >= TEXT_SLOT && id < TEXT_SLOT + TEXT_SLOTS)) {
        return s_text_original(id);
    }
    char name[TEXT_BYTES], out[TEXT_BYTES];

    // The spaceship challenges' menus: a title, then its reward line.
    if (s_text_disc >= 0 && (s_level == 5 || s_level == 10 || s_level == 15)) {
        const int planet = s_level == 5 ? 0 : s_level == 10 ? 1 : 2;
        for (int k = 0; k < 4; ++k) {
            if (k_text_discs[s_text_disc].titles[planet][k] == id) {
                s_challenge_case = k;
                s_won_place = text_challenge_place(k);
                s_won_level = s_level;
            }
        }
        // Its results, after the first win: "You won X." for the bolts (or the story's coordinates).
        const int won = s_won_place >= 0 && s_won_level == s_level
                        && ((s_challenge_case >= 1 && id == k_text_discs[s_text_disc].won_line)
                            || (s_challenge_case == 0 && id == TEXT_COORDS_DOWNLOADED + k_story_coords[planet]));
        if (won) {
            const char* line = text_game(k_text_discs[s_text_disc].won_line);
            const char* number = line != NULL ? strchr(line, '%') : NULL;
            if (number != NULL) {
                reward_in_sentence(s_plan.reward[s_won_place], name, sizeof name);
                snprintf(out, sizeof out, "%.*s%s.", (int)(number - line), line, name);
                const int32_t at = text_put(out);
                if (at != 0) {
                    return at;
                }
            }
        }
        // The first challenge's menu draws a reward line only for a replay's bolts, so before its
        // first win its description says the reward, with the game's own "Reward: " in front, on a
        // line of its own (box_lines).
        if (id == k_text_discs[s_text_disc].story_text[planet]) {
            const int i = text_challenge_place(0);
            const char* text = text_game(id);
            const char* line = text_game(k_text_discs[s_text_disc].reward_line);
            if (i >= 0 && text != NULL && line != NULL) {
                const char* number = strchr(line, '%');
                const size_t keep = number != NULL ? (size_t)(number - line) : 0;
                char story[2 * TEXT_BYTES];
                reward_text(s_plan.reward[i], name, sizeof name);
                char reward[2 * TEXT_BYTES];
                snprintf(reward, sizeof reward, "%.*s%s", (int)keep, line, name);
                box_lines(story, sizeof story, text, reward);
                const int32_t at = text_put_long(story);
                if (at != 0) {
                    return at;
                }
            }
        }
        // The race (NTSC), its platinum bolt's place shuffled and not won: its description ends with
        // both reward lines, and its reward line is empty; its own place won (or not shuffled), with
        // "All Rings: X" alone, over the game's reward line (race_lines).
        if (s_challenge_case == 3 && strcmp(k_text_discs[s_text_disc].version, "ntsc") == 0
            && (id == k_race_text_ntsc[planet] || id == k_text_discs[s_text_disc].reward_line)) {
            const int i = text_challenge_place(3);
            const int bolt = text_place_of(R2K_PLATINUM, s_level * 4);
            const char* text = text_game(k_race_text_ntsc[planet]);
            const char* line = text_game(k_text_discs[s_text_disc].reward_line);
            if (bolt >= 0 && text != NULL && line != NULL) {
                const char* number = strchr(line, '%');
                char reward[2 * TEXT_BYTES], rings[2 * TEXT_BYTES], race[RACE_SLOTS * TEXT_BYTES];
                if (i >= 0) {
                    reward_text(s_plan.reward[i], name, sizeof name);
                    snprintf(reward, sizeof reward, "%.*s%s", number != NULL ? (int)(number - line) : 0, line, name);
                }
                reward_text(s_plan.reward[bolt], name, sizeof name);
                snprintf(rings, sizeof rings, "All Rings: %s", name);
                if (race_lines(race, sizeof race, text, i >= 0 ? reward : NULL, rings)) {
                    const int32_t at = id == k_race_text_ntsc[planet] ? text_put_wide(race, RACE_SLOTS)
                                       : i >= 0                       ? text_put("")
                                                                      : s_text_original(id);
                    if (at != 0) {
                        return at;
                    }
                }
            }
        }
        if (id == k_text_discs[s_text_disc].reward_line) {
            const int i = text_challenge_place(s_challenge_case);
            /* The last challenge, the race, has the planet's platinum bolt on its course: its line
             * names that place's reward too, on a line of its own ("All Rings: X", box_lines). */
            const int bolt = s_challenge_case == 3 ? text_place_of(R2K_PLATINUM, s_level * 4) : -1;
            const char* line = text_game(id);
            if ((i >= 0 || bolt >= 0) && line != NULL) {
                const char* number = strchr(line, '%');
                const size_t keep = number != NULL ? (size_t)(number - line) : 0;
                char rings[TEXT_BYTES] = "";
                char full[2 * TEXT_BYTES];
                if (bolt >= 0) {
                    char bolt_name[TEXT_BYTES];
                    reward_text(s_plan.reward[bolt], bolt_name, sizeof bolt_name);
                    snprintf(rings, sizeof rings, "All Rings: %s", bolt_name);
                }
                char reward[2 * TEXT_BYTES];
                if (i >= 0) {
                    reward_text(s_plan.reward[i], name, sizeof name);
                    snprintf(reward, sizeof reward, "%.*s%s", (int)keep, line, name);
                } else {
                    /* the race already won: the game's own line (its bolts) */
                    snprintf(reward, sizeof reward, "%s", line);
                }
                if (rings[0] != '\0') {
                    box_lines(full, sizeof full, reward, rings);
                } else {
                    snprintf(full, sizeof full, "%s", reward);
                }
                const int32_t at = text_put_long(full);
                if (at != 0) {
                    return at;
                }
            }
        }
    }

    // The Giant Clank pads (Dobbo's to its orbit's Thug Leader, Damosel's to the Mothership) and
    // Maktar's portal to the Jamming Array: their notice, with the reward after it.
    if (s_text_disc >= 0) {
        const int* clank = k_text_discs[s_text_disc].clank;
        const int* portal = k_text_discs[s_text_disc].portal;
        int i = -1;
        if ((id == clank[0] || id == clank[2]) && s_level == R2_DOBBO) {
            i = text_place_of(R2K_COORD, R2_JOBA); /* Dobbo: Defeat Thug Leader: Joba's coordinates */
        } else if ((id == clank[1] || id == clank[2]) && s_level == R2_DAMOSEL) {
            i = text_place_of(R2K_GIVE, R2_MAPPER); /* Damosel: Defeat Mothership: the Mapper */
        } else if ((id == portal[0] || id == portal[1]) && s_level == R2_MAKTAR) {
            i = text_place_of(R2K_COORD, R2_BARLOW); /* Maktar: Deactivate Jamming Array */
        } else if ((id == k_text_discs[s_text_disc].terminal[0] || id == k_text_discs[s_text_disc].terminal[1])
                   && s_level == R2_DOBBO) {
            i = text_place_of(R2K_COORD, 10); /* Dobbo: Facility Terminal: Hrugis Cloud's coordinates */
        } else if ((id == k_text_discs[s_text_disc].bots[0] || id == k_text_discs[s_text_disc].bots[1])
                   && s_level == 6) {
            i = text_place_of(R2K_COORD, 7); /* Notak: Worker Bots: Siberius's coordinates */
        } else if (text_among(id, k_text_discs[s_text_disc].telescreen, 2) && s_level == 17) {
            i = text_place_of(R2K_COORD, 18); /* Smolg: Mutant Crab: Damosel's coordinates (the purchase) */
        } else if (text_among(id, k_text_discs[s_text_disc].shady, 2) && s_level == R2_JOBA) {
            i = text_place_of(R2K_GIVE, R2_LEVITATOR); /* Joba: Shady Salesman - Levitator */
        } else if (text_among(id, k_text_discs[s_text_disc].hypnotist, 3) && s_level == R2_DAMOSEL) {
            i = text_place_of(R2K_GIVE, R2_HYPNOMATIC); /* Damosel: Hypnotist */
        } else if (text_among(id, k_text_discs[s_text_disc].mystic, 2) && s_level == 19) {
            i = text_place_of(R2K_PART, 2); /* Grelbin: Mystic More Moonstones - Hypnomatic Part */
        } else if (text_among(id, k_text_discs[s_text_disc].plumber, 2) && s_level == R2_ARANOS_PRISON) {
            i = text_place_of(R2K_DIRECT, R2_QWARK_STATUETTE); /* Aranos: Plumber - Qwark Statuette */
        } else if (text_among(id, k_text_discs[s_text_disc].trader, 2) && s_level == 12) {
            i = text_place_of(R2K_GIVE, R2_ARMOR_MAGNETIZER); /* Todano: Stuart Zurgo Trade */
        }
        if (i >= 0) {
            const int32_t at = text_with_reward(id, i);
            if (at != 0) {
                return at;
            }
        }
    }

    // The arenas' "You have earned the \x0cGravity Boots\x08" screens, at the win: the reward the place
    // gave, in the item's colour ("the Sheepinator", "a Platinum Bolt"). The place is had by then.
    if (s_text_disc >= 0 && (s_level == R2_MAKTAR || s_level == R2_JOBA)) {
        static const int k_won_items[3] = {R2_ELECTROLYZER, R2_GRAVITY_BOOTS, R2_INFILTRATOR};
        for (int k = 0; k < 3; ++k) {
            if (id != k_text_discs[s_text_disc].arena_won[k] || (k == 0) != (s_level == R2_MAKTAR)) {
                continue;
            }
            const int i = s_location_of[k_won_items[k]];
            const char* text = text_game(id);
            const char* open = text != NULL ? strchr(text, '\x0c') : NULL;
            const char* close = open != NULL ? strchr(open, '\x08') : NULL;
            if (i < 0 || !s_plan.shuffled[i] || close == NULL) {
                break;
            }
            // The game's article before the name ("the ", "an ") goes: the reward's own is put.
            size_t keep = (size_t)(open - text);
            if (keep >= 4 && strncmp(open - 4, "the ", 4) == 0) {
                keep -= 4;
            } else if (keep >= 3 && strncmp(open - 3, "an ", 3) == 0) {
                keep -= 3;
            } else if (keep >= 2 && strncmp(open - 2, "a ", 2) == 0) {
                keep -= 2;
            }
            reward_in_sentence(s_plan.reward[i], name, sizeof name);
            snprintf(out, sizeof out, "%.*s%s\x0c%s%s", (int)keep, text,
                     s_plan.reward[i].kind == R2R_ITEM ? "the " : "", name, close);
            const int32_t at = text_put(out);
            if (at != 0) {
                return at;
            }
            break;
        }
    }

    // The arenas' challenge menus: while one is on screen, a title naming its place's item names
    // the place's reward (Maktar's Electrolyzer, Joba's Gravity Boots and Infiltrator).
    if (s_text_disc >= 0 && (s_level == R2_MAKTAR || s_level == R2_JOBA)) {
        if (id == k_text_discs[s_text_disc].arena_footer) {
            s_arena_seen = s_text_frame;
        } else if (s_text_frame - s_arena_seen <= 1u) {
            static const int k_maktar[] = {R2_ELECTROLYZER}, k_joba[] = {R2_GRAVITY_BOOTS, R2_INFILTRATOR};
            const int* items = s_level == R2_MAKTAR ? k_maktar : k_joba;
            const int count = s_level == R2_MAKTAR ? 1 : 2;
            const char* text = text_game(id);
            for (int k = 0; text != NULL && k < count; ++k) {
                const int i = text_place_of(R2K_GIVE, items[k]);
                const int32_t own = item_text_id(items[k], RECORD_NAME);
                const char* own_name = i >= 0 && own > 0 ? text_game(own) : NULL;
                if (own_name == NULL || !*own_name) {
                    continue;
                }
                char from[TEXT_BYTES];
                snprintf(from, sizeof from, "%s", own_name);
                text = text_game(id);
                reward_text(s_plan.reward[i], name, sizeof name);
                if (text != NULL && text_swap(text, from, name, out, sizeof out)) {
                    const int32_t at = text_put(out);
                    if (at != 0) {
                        return at;
                    }
                }
            }
        }
    }

    // The hoverbike races' menus: a race's "Prize:", then its place's reward alone (the game's bolts
    // or " ?" cut while the line is drawn, race_cut). Races 2 to 5 are
    // places with Extra Hoverbike Race Locations (R2K_RACE: Barlow's keys 0..3, Joba's 4..7).
    if (s_text_disc >= 0 && id == k_text_discs[s_text_disc].race_reward
        && (s_level == R2_BARLOW || s_level == R2_JOBA) && s_api->relocate_level_data != NULL) {
        const int joba = s_level == R2_JOBA;
        const uint32_t index = joba ? k_text_discs[s_text_disc].race_index_joba
                                    : k_text_discs[s_text_disc].race_index;
        const uint32_t at = s_api->relocate_level_data(s_level, index);
        int32_t race;
        memcpy(&race, OPENRAC_G(s_api, at), 4);
        const int i = race >= 1 && race <= 4 ? text_place_of(R2K_RACE, (joba ? 4 : 0) + race - 1)
                      : race != 0 ? -1
                      : joba      ? text_place_of(R2K_GIVE, R2_CHARGE_BOOTS)
                                  : text_place_of(R2K_COORD, R2_FELTZIN); /* the Transmission */
        const char* word = text_game(id);
        if (i >= 0 && word != NULL) {
            reward_text(s_plan.reward[i], name, sizeof name);
            prize_line(word, name, out, sizeof out);
            const int32_t put = text_put(out);
            if (put != 0) { /* a game address: the port's slots may be past 0x7FFFFFFF */
                race_cut(index + k_race_formats[0], index + k_race_formats[1]);
                return put;
            }
        }
    }

    // The arenas' menus: a challenge's reward in the times won's box (arena_prize_hook).
    if (box >= 0 && s_text_disc >= 0 && id == k_text_discs[s_text_disc].arena_footer - 1) {
        if (box != s_box_place || s_text_frame - s_box_seen > 2u) {
            s_box_place = box;
            s_box_since = s_text_frame;
        }
        s_box_seen = s_text_frame;
        reward_text(s_plan.reward[box], name, sizeof name);
        box_scroll(name, s_text_frame - s_box_since, out, sizeof out);
        const int32_t put = text_put(out);
        if (put != 0) {
            const uint32_t f = k_text_discs[s_text_disc].arena_times[s_level == R2_MAKTAR ? 0 : 1];
            race_cut(f, f);
            s_arena_cut = 1;
            return put;
        }
    }

    // The vendor's row under the cursor: the reward's name, its description.
    const int v = text_vendor_place();
    if (v >= 0) {
        const int item = r2_locations[v].key;
        const r2_reward r = s_plan.reward[v];
        if (id == item_text_id(item, RECORD_NAME)) {
            reward_text(r, name, sizeof name);
            const int32_t at = text_put(name);
            if (at != 0) {
                return at;
            }
        } else if (id == item_text_id(item, RECORD_DESC)) {
            const int32_t desc = r.kind == R2R_ITEM ? item_text_id(r.value, RECORD_DESC) : 0;
            if (desc > 0) {
                return s_text_original(desc);
            }
            reward_text(r, name, sizeof name);
            const int32_t at = text_put(name);
            if (at != 0) {
                return at;
            }
        }
    }

    // A coordinates place's notice ("Downloading coordinates to Maktar Nebula", the game's
    // TEXT_COORDS_DOWNLOADED + the planet, as its scene unlocks the planet): its reward, said as the
    // game says a thing got.
    if (s_text_disc >= 0 && id > TEXT_COORDS_DOWNLOADED && id <= TEXT_COORDS_LAST) {
        const int planet = id - TEXT_COORDS_DOWNLOADED;
        const int i = s_coord_of[planet];
        if (i >= 0 && r2_locations[i].level == s_level && had(i)
            && !(s_plan.reward[i].kind == R2R_COORD && s_plan.reward[i].value == planet)) {
            const int32_t at = text_got(i);
            if (at != 0) {
                return at;
            }
        }
    }

    // The OmniWrench upgrade's message at Tabora's and Aranos Prison's sellers (its help: the title
    // "Wrench Upgrade", then "Your wrench has been upgraded!" or "Your wrench now does more damage!"),
    // their place had: the reward the place gave, when it is no wrench upgrade.
    if (s_level == R2_TABORA || s_level == R2_ARANOS_PRISON) {
        const int i = s_wrench_of[s_level == R2_TABORA ? 0 : 1];
        const char* text = i >= 0 && s_plan.shuffled[i] && had(i) && s_plan.reward[i].kind != R2R_WRENCH ? text_game(id) : NULL;
        if (text != NULL && strcmp(text, "Wrench Upgrade") == 0) {
            reward_text(s_plan.reward[i], name, sizeof name);
            const int32_t at = text_put(name);
            if (at != 0) {
                return at;
            }
        } else if (text != NULL && (strncmp(text, "Your wrench has been upgraded", 29) == 0
                                    || strcmp(text, "Your wrench now does more damage!") == 0)) {
            const int32_t at = text_got(i);
            if (at != 0) {
                return at;
            }
        }
    }

    // The game's "You got the \x0cDynamo\x08!" (an item, a part, a platinum bolt, a boost got here):
    // the reward of the place it was got at, in the item's colour.
    if (s_text_disc >= 0) {
        const char* text = text_game(id);
        const int i = text != NULL ? got_place(text) : -1;
        if (i >= 0) {
            const int32_t at = text_got(i);
            if (at != 0) {
                return at;
            }
        }
    }

    // A giver's update (an NPC's sale, a prize): the item it gives named as its reward.
    for (int k = 0; s_giving_items != NULL && k < s_giving_count; ++k) {
        const int item = s_giving_items[k];
        const int i = s_location_of[item];
        if (!text_place(i)) {
            continue;
        }
        const r2_reward r = s_plan.reward[i];
        if (r.kind == R2R_ITEM && r.value == item) {
            continue; /* it gives what it says */
        }
        const int32_t own = item_text_id(item, RECORD_NAME);
        const char* own_name = own > 0 ? text_game(own) : NULL;
        const char* text = text_game(id);
        if (own_name == NULL || text == NULL) {
            continue;
        }
        char from[TEXT_BYTES];
        snprintf(from, sizeof from, "%s", own_name);
        reward_text(r, name, sizeof name);
        if (text_swap(text, from, name, out, sizeof out)) {
            const int32_t at = text_put(out);
            if (at != 0) {
                return at;
            }
        }
    }
    return s_text_original(id);
}

static void text_install(const openrac_api* api, openrac_mod* mod) {
    s_text_original = NULL;
    s_text_game = NULL;
    s_text_disc = -1;
    s_text_slot = 0;
    s_giving_items = NULL;
    s_challenge_case = -1;
    s_won_place = -1;
    s_won_level = -1;
    // Show what places give (rac2_show_rewards): off, the game's own words (no hook taken).
    if (!api->setting_bool(mod, "rac2_show_rewards")) {
        return;
    }
    for (size_t k = 0; k < sizeof k_text_discs / sizeof k_text_discs[0]; ++k) {
        if (strcmp(k_text_discs[k].version, s_disc->version) == 0) {
            s_text_disc = (int)k;
        }
    }
    if (s_text_disc < 0 || api->function == NULL
        || !try_hook(api, mod, "rac2.text.by_id", "i32(i32)", (void*)text_hook, (void**)&s_text_original)) {
        log_line(OPENRAC_LOG_WARN, "item randomizer: the vendors, the NPCs and the spaceship challenges "
                                   "name the game's items, not the rewards: this OpenRAC has no hook "
                                   "point rac2.text.by_id");
        s_text_original = NULL;
        return;
    }
    s_text_game = (int32_t (*)(int32_t))api->function(k_text_discs[s_text_disc].text_fn);
    // The arenas' prize, for the reward in their menus: without it, the game's menu.
    s_arena_words = 0;
    s_arena_box = s_box_place = -1;
    s_arena_win = 0;
    if (!try_hook(api, mod, "rac2.arena.prize", "i32(i32)", (void*)arena_prize_hook, (void**)&s_arena_prize)) {
        s_arena_prize = NULL;
    }
}
