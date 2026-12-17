/* Clank's pack is Ratchet's item slot 3 (the hero + 0x1090, 0x50 bytes a slot, its item at +0x28:
 * OpenRAC's figure_items.c). Retail wears the Heli-Pack there when it is owned, and the mods show
 * it owned while the hero's update runs, so that the Thruster-Pack's glides work (their input tests
 * the Heli-Pack). So a Thruster-Pack had without the Heli-Pack left Ratchet wearing the Heli-Pack,
 * and its moves were his. While that is so, the Thruster-Pack is put on as the game equips a pack
 * (GiveItem with equip), the banner and the pack's obtained byte as they were: the Heli-Pack is no
 * one's until it is had, and not in the menu to choose. */
#define HERO_PACK_ITEM 0x1188u
#define THRUSTER_WORN_WAIT 30
static int s_thruster_wait;

static void thruster_worn(void) {
    if (s_thruster_wait > 0) {
        --s_thruster_wait;
        return;
    }
    if (!return_ship_active() || *byte_at(s_disc->hero_clank)) {
        return;
    }
    swaps_suspend();
    const int due = *owned(ITEM_THRUSTER_PACK) && !*owned(ITEM_HELI_PACK)
                    && get32(byte_at(s_disc->hero + HERO_PACK_ITEM)) == ITEM_HELI_PACK;
    if (due) {
        const uint8_t was = *obtained(ITEM_THRUSTER_PACK);
        kept_banner banner;
        banner_keep(&banner);
        s_item_give(ITEM_THRUSTER_PACK, 1);
        banner_put_back(&banner);
        *obtained(ITEM_THRUSTER_PACK) = was;
        s_thruster_wait = THRUSTER_WORN_WAIT;
        log_line(OPENRAC_LOG_INFO, "Thruster-Pack put on: the Heli-Pack is not had yet");
    }
    swaps_resume();
}
