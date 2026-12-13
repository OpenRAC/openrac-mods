/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdint.h>
#include <string.h>
typedef uint32_t openrac_gaddr;
enum { ITEM_HELI_PACK = 2, ITEM_THRUSTER_PACK = 3, ITEM_HYDRO_PACK = 4 };
#define MOBY_STATE 0x20u
#define MOBY_PVARS 0x78u
static uint8_t memory[0x400];
static void* s_api;
#define OPENRAC_G(api, address) ((void)(api), memory + (address))
#define OPENRAC_GREF(api, type, address) (*(type*)OPENRAC_G(api, address))
static int32_t i32_at(openrac_gaddr a) { int32_t v; memcpy(&v, memory + a, 4); return v; }
#include "../../item-randomizer/src/pack_purchase_dialog.inc"

enum { MOBY = 0x100, VARS = 0x200 };
static void npc(uint8_t state, uint8_t set_up, int16_t entry) {
    memset(memory, 0, sizeof memory);
    const int32_t vars = VARS;
    memcpy(memory + MOBY + MOBY_PVARS, &vars, 4);
    memory[MOBY + MOBY_STATE] = state;
    memory[VARS + 9] = set_up;
    memcpy(memory + VARS + 0x36, &entry, 2);
}
static int16_t entry(void) { int16_t e; memcpy(&e, memory + VARS + 0x36, 2); return e; }

int main(void) {
    /* Had: the record stays set up with no entry, even when the game cleared byte 9 to set it
     * up again (which would put the sale back), and the pack is not owned. */
    for (int item = ITEM_HELI_PACK; item <= ITEM_HYDRO_PACK; item += 2) {
        npc(1, 0, 0);
        sync_pack_purchase_dialog(MOBY, item, 1);
        assert(memory[VARS + 9] == 1 && entry() == -1);
        npc(1, 1, 0);
        sync_pack_purchase_dialog(MOBY, item, 1);
        assert(memory[VARS + 9] == 1 && entry() == -1);
        /* Not had: a closed offer is set up again; an open one is left alone. */
        sync_pack_purchase_dialog(MOBY, item, 0);
        assert(memory[VARS + 9] == 0);
        npc(1, 1, 0);
        sync_pack_purchase_dialog(MOBY, item, 0);
        assert(memory[VARS + 9] == 1 && entry() == 0);
        /* Outside the idle state (talking, buying), nothing is touched. */
        npc(2, 0, 0);
        sync_pack_purchase_dialog(MOBY, item, 1);
        assert(memory[VARS + 9] == 0 && entry() == 0);
    }
    /* Bob: had moves him to his no-dialogue state; not had runs his setup again. */
    npc(1, 0, 0);
    sync_pack_purchase_dialog(MOBY, ITEM_THRUSTER_PACK, 1);
    assert(memory[MOBY + MOBY_STATE] == 3 && entry() == 0);
    sync_pack_purchase_dialog(MOBY, ITEM_THRUSTER_PACK, 0);
    assert(memory[MOBY + MOBY_STATE] == 0);
    return 0;
}
