/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando's vendors as slots (included by rac2.c): Randomize Megacorp Vendor and Randomize
 * Gadgetron Vendor, as ArchipelagoRAC2 has them (its runtime's vendor and vendor_price, from
 * APRac2's vendor, MIT).
 *
 * The vendor's menu state is at 0x21F240 on NTSC-U v1.01 (discs2.h, vendor): its kind at +0x50
 * (0: the weapons' vendors; the armor, mods and ship menus keep the game's code), +0x744 0 for
 * Megacorp's and else Gadgetron's, the cursor at +0x80, the list's length at +0x740 and the list
 * at +0x140, entries of six words: the item, 1 for ammunition, the model, then three the game uses.
 *
 * Vendor_BuildList (rac2.vendor.build_list) builds the list from the vendor's unlock list (Megacorp's:
 * a weapon from the planet it is first sold on onwards, in the planets' order; a weapon owned as its
 * ammunition only) or Gadgetron's six. The mod lets it and keeps its ammunition rows; the weapons'
 * rows are the seed's slots of that vendor not bought whose planet the player can go to, on every
 * planet's vendor, each with the slot weapon's own model (its record's, as the game draws it; the
 * reward is named when bought), and the ammunition rows after them. A vendor on screen when a planet
 * opens is listed again at once (vendor_tick). Buying a slot is the game's
 * GiveInventoryItem of its weapon, which give_hook turns into that slot's reward;
 * Vendor_Price (rac2.vendor.price) asks the slot weapon's own price.
 */

static void (*s_vendor_build)(int32_t hide);
static int32_t (*s_vendor_price)(void);

#define VENDOR_KIND 0x50u
#define VENDOR_CURSOR 0x80u
#define VENDOR_LIST 0x140u
#define VENDOR_COUNT 0x740u
#define VENDOR_GADGETRON 0x744u
#define VENDOR_ENTRY 0x18u
#define VENDOR_MAX 64
#define VENDOR_SCREEN 5
#define VENDOR_PRICE_SHOWN 0xCDB /* the game's price word in a weapon's row (Vendor_Price gives it) */
#define RECORD_MODEL 0x14        /* a weapon record's model, its moby class (the row's third word) */
#define VENDOR_RECORD 0xE0       /* a weapon record's size */

/* Whether the player can go to `level`: it is the level loaded, or its coordinates are had (with
 * Shuffle coordinates, the seed's: a start's or a reward had; else the game's, on the ship's map).
 * A slot is for sale only on a planet the player can go to: the game sells a weapon from the level
 * it is first sold on onwards, in the planets' order, which a seed's coordinates do not follow (on
 * Boldan, Joba's Spiderbot Glove though Joba is not on the map). Its place needs its planet's
 * coordinates in the logic too. */
static int vendor_planet_open(int level) {
    if (level == s_level) {
        return 1;
    }
    if (s_plan.settings.rac2 & R2O_COORDS) {
        return planet_had(level);
    }
    return level >= 0 && level < 32 && *byte_at(s_disc->map + (uint32_t)level) != 0;
}

/* Whether place i is a slot of the vendor on screen that the seed shuffles. */
static int vendor_slot(int i, int gadgetron) {
    return i >= 0 && s_plan.shuffled[i]
           && r2_locations[i].kind == (gadgetron ? R2K_GADGETRON : R2K_MEGACORP);
}

/* The open planets' mask (vendor_planet_open), to list a vendor again when it changes on screen. */
static uint32_t vendor_open_mask(void) {
    uint32_t m = 0;
    for (int level = 0; level < 32; ++level) {
        if (vendor_planet_open(level)) {
            m |= (uint32_t)1 << level;
        }
    }
    return m;
}
static uint32_t s_vendor_mask;

static void vendor_hook(int32_t hide) {
    const uint32_t root = s_disc->vendor;
    s_vendor_build(hide);
    if (!rando_on() || field32(root, VENDOR_KIND) != 0) {
        return;
    }
    const int gadgetron = field32(root, VENDOR_GADGETRON) != 0;
    if (!(s_plan.settings.rac2 & (gadgetron ? R2O_GADGETRON : R2O_MEGACORP))) {
        return;
    }

    // The game's ammunition rows, as it lists them.
    int32_t ammo[VENDOR_MAX][6], weapons[VENDOR_MAX][6];
    int ammos = 0, weapon_count = 0;
    int n = (int)field32(root, VENDOR_COUNT);
    n = n < 0 ? 0 : n > VENDOR_MAX ? VENDOR_MAX : n;
    for (int k = 0; k < n; ++k) {
        int32_t e[6];
        memcpy(e, field_at(root, (int32_t)(VENDOR_LIST + (uint32_t)k * VENDOR_ENTRY)), sizeof e);
        if (e[1] == 1) {
            memcpy(ammo[ammos++], e, sizeof e);
        }
    }

    // The slots for sale: each of this vendor's not bought whose planet the player can go to, in
    // the places' order (the planets'), wherever the vendor is: a planet's coordinates had, its
    // slots are on every planet's vendor. Each row is the slot weapon's, as the game makes it (its
    // record's model; the price is Vendor_Price's), so a weapon the player has from elsewhere still
    // sells as its slot. Not the game's own rows: it lists a weapon from the planet it is first sold
    // on onwards, in the planets' order, and a weapon owned as ammunition only.
    for (size_t i = 0; i < r2_location_count && weapon_count < VENDOR_MAX; ++i) {
        if (!vendor_slot((int)i, gadgetron) || had((int)i)
            || !vendor_planet_open(r2_locations[i].level)) {
            continue;
        }
        const int item = r2_locations[i].key;
        int32_t model;
        memcpy(&model, field_at(s_disc->weapon_table, (int32_t)*byte_at(s_disc->subid + (uint32_t)item)
                                                          * (int32_t)VENDOR_RECORD + RECORD_MODEL), 4);
        const int32_t e[6] = {item, 0, model, VENDOR_PRICE_SHOWN, 0, 0};
        memcpy(weapons[weapon_count++], e, sizeof e);
    }

    // The slots for sale, then the ammunition, in one list as the game's own vendor has them.
    int count = 0;
    for (int k = 0; k < weapon_count && count < VENDOR_MAX; ++k) {
        memcpy(field_at(root, (int32_t)(VENDOR_LIST + (uint32_t)count++ * VENDOR_ENTRY)), weapons[k], VENDOR_ENTRY);
    }
    for (int k = 0; k < ammos && count < VENDOR_MAX; ++k) {
        memcpy(field_at(root, (int32_t)(VENDOR_LIST + (uint32_t)count++ * VENDOR_ENTRY)), ammo[k], VENDOR_ENTRY);
    }
    set_field32(root, VENDOR_COUNT, (uint32_t)count);
    int cursor = (int)field32(root, VENDOR_CURSOR);
    cursor = cursor < 0 ? 0 : cursor > count - 1 ? (count > 0 ? count - 1 : 0) : cursor;
    set_field32(root, VENDOR_CURSOR, (uint32_t)cursor);
    s_vendor_mask = vendor_open_mask();
}

/* A vendor on screen when a planet opens (its coordinates had there, or received): listed again
 * at once, its new slots with it. */
static void vendor_tick(void) {
    if (s_vendor_build == NULL || (int32_t)get32(s_disc->screen) != VENDOR_SCREEN
        || field32(s_disc->vendor, VENDOR_KIND) != 0) {
        return;
    }
    if (vendor_open_mask() != s_vendor_mask) {
        vendor_hook(0);
    }
}

static int32_t vendor_price_hook(void) {
    const uint32_t root = s_disc->vendor;
    if (!rando_on()) {
        return s_vendor_price();
    }
    const int cursor = (int)field32(root, VENDOR_CURSOR);
    const int size = (int)field32(root, VENDOR_COUNT);
    if (cursor < 0 || cursor >= size || size > VENDOR_MAX) {
        return s_vendor_price();
    }
    int32_t e[6];
    memcpy(e, field_at(root, (int32_t)(VENDOR_LIST + (uint32_t)cursor * VENDOR_ENTRY)), sizeof e);
    const int item = e[0];
    if (e[1] != 0 || e[4] != 0 || e[5] != 0 || item <= 0 || item >= R2_ITEM_COUNT
        || !vendor_slot(s_location_of[item], field32(root, VENDOR_GADGETRON) != 0)) {
        return s_vendor_price();
    }
    // The slot weapon's own price: its base record, whatever the player's copy is.
    uint8_t* subid = byte_at(s_disc->subid + (uint32_t)item);
    const uint8_t real = *subid;
    *subid = (uint8_t)item;
    const int32_t price = s_vendor_price();
    *subid = real;
    return price;
}

static int vendor_install(const openrac_api* api, openrac_mod* mod) {
    return need_hook(api, mod, "rac2.vendor.build_list", "void(i32)", (void*)vendor_hook,
                     (void**)&s_vendor_build, "Randomize Megacorp Vendor and Gadgetron Vendor")
           || need_hook(api, mod, "rac2.vendor.price", "i32()", (void*)vendor_price_hook,
                        (void**)&s_vendor_price, "Randomize Megacorp Vendor and Gadgetron Vendor");
}
