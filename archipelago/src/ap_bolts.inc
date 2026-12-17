/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 * Bolts (the APWorld's bolt options, after Panda291's RAC1 world):
 *  - a bolt pack received adds pack_size_bolts bolts, once per game: the packs a save has been paid
 *    are kept in the mod's save record (menu_store, archipelago.c);
 *  - each bolt picked up counts enable_bolt_multiplier times, and one the Metal Detector dug up
 *    metal_bolt_multiplier times. The game has no multiplier of its own: collect_bolt adds the
 *    bolt's value, and the hook adds the rest.
 * An older APWorld's slot data has none of these options, and the game's bolts stay as they are.
 */

/* The bolt count (gBolts; PAL D_0015EE98, NTSC-U D_0015ED98), and the most the game shows. */
#define BOLTS_MAX 9999999
/* The Metal Detector's buried bolts (the moby its update digs bolts out of: oclass 0x25D). */
#define BURIED_BOLTS_OCLASS 0x25D
#define MOBY_OCLASS 0xA6u
#define MOBY_PARENT 0xB8u

static int s_bolt_packs;      /* bolt packs received */
static uint32_t s_bolt_paid;  /* bolt packs this game has been paid (its save data) */
static int s_bolt_warned;
static openrac_rac1_Moby_CollectBolt s_collect_bolt;

static uint8_t* bolt_count(void) {
    return byte_at(strcmp(s_disc->version, "pal") == 0 ? 0x15EE98u : 0x15ED98u);
}

static void add_bolts(int64_t bolts) {
    uint8_t* count = bolt_count();
    int64_t total = (int64_t)get32(count) + bolts;
    set32(count, (int32_t)(total > BOLTS_MAX ? BOLTS_MAX : total < 0 ? 0 : total));
}

/* The packs paid are kept in the mod's save record with the room (menu_store, archipelago.c). */

/* With the player in control of a judged game of this room: the packs not yet paid. */
static void bolt_pack_tick(void) {
    const int size = ap_client_option("pack_size_bolts");
    if (size <= 0 || s_bolt_packs <= (int)s_bolt_paid) return;
    if (!s_menu_save) {
        // Without save data a pack would be paid again on each load: none are.
        if (!s_bolt_warned) {
            s_api->play_notice(s_mod, "Bolt packs need OpenRAC interface 1.16 or newer");
            s_notice_ticks = NOTICE_TICKS;
            s_bolt_warned = 1;
        }
        return;
    }
    add_bolts((int64_t)(s_bolt_packs - (int)s_bolt_paid) * size);
    s_bolt_paid = (uint32_t)s_bolt_packs;
    menu_store();
}

/* Whether a bolt came out of the Metal Detector's buried bolts: its source, the moby it was spawned
 * from, is of their class (still in the moby table, deleted only since). */
static int dug_up(openrac_gaddr bolt) {
    const uint32_t parent = (uint32_t)i32_at(bolt + MOBY_PARENT);
    if (parent == 0) return 0;
    int16_t oclass;
    memcpy(&oclass, OPENRAC_G(s_api, parent + MOBY_OCLASS), sizeof oclass);
    return oclass == BURIED_BOLTS_OCLASS;
}

static void collect_bolt_hook(openrac_gaddr bolt) {
    const int32_t before = get32(bolt_count());
    const int multiplier = ap_client_option(dug_up(bolt) ? "metal_bolt_multiplier" : "enable_bolt_multiplier");
    s_collect_bolt(bolt);
    const int32_t value = get32(bolt_count()) - before;
    if (multiplier > 1 && value > 0) add_bolts((int64_t)value * (multiplier - 1));
}
