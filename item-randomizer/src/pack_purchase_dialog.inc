/* SPDX-License-Identifier: GPL-3.0-or-later */

/* Keep the pack NPC's sale state tied to its location check. The native
 * update still initializes the NPC and finishes any purchase in progress.
 *
 * The NPC's talk record starts its pvars: byte 9 says the record is set up, and the s16 at 0x36
 * is the dialogue entry offered, -1 for none. Retail closes the offer only on the level's first
 * update, and only when the pack itself is owned; Npc_TryStartDialog sets the record up again
 * (DialogRequest_Init, which puts the entry back) whenever byte 9 is clear, and pressing the
 * button on the sale entry takes its price. So once the location is had, the record is kept set
 * up with no entry each idle frame, whatever the pack's ownership: no prompt, no second sale. */
static void sync_pack_purchase_dialog(openrac_gaddr moby, int item, int collected) {
    uint8_t* state = (uint8_t*)OPENRAC_G(s_api, moby + MOBY_STATE);
    if (item == ITEM_THRUSTER_PACK) {
        if (collected && *state == 1) {
            *state = 3; /* Bob's retail state with no dialogue. */
        } else if (!collected && *state == 3) {
            *state = 0; /* Run his normal initialization again. */
        }
        if (*state != 1) {
            return;
        }
    }
    if (*state == 1) {
        const openrac_gaddr vars = (openrac_gaddr)i32_at(moby + MOBY_PVARS);
        if (!vars) {
            return;
        }
        if (collected) {
            OPENRAC_GREF(s_api, uint8_t, vars + 9u) = 1;
            OPENRAC_GREF(s_api, int16_t, vars + 0x36u) = -1;
        } else if (OPENRAC_GREF(s_api, int16_t, vars + 0x36u) == -1) {
            /* Npc_TryStartDialog initializes the request when this byte is clear. */
            OPENRAC_GREF(s_api, uint8_t, vars + 9u) = 0;
        }
    }
}
