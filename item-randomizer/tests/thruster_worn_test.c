/* The Thruster-Pack had without the Heli-Pack is the pack Ratchet wears (thruster_worn.inc). */
#include <assert.h>
#include <string.h>
#include "openrac/openrac_mod.h"
#include "rando.h"
#define HERO 0x100u
#define CLANK 0x50u
static uint8_t mem[0x2000];
static uint8_t own[RANDO_ITEM_COUNT], got[RANDO_ITEM_COUNT];
static int active = 1, gives, swapped;
static char banner_text[16] = "kept";
static const struct { unsigned hero_clank, hero; } disc = {CLANK, HERO}, *s_disc = &disc;
static int return_ship_active(void) { return active; }
static uint8_t* byte_at(unsigned p) { return mem + p; }
static uint8_t* owned(int item) { return own + item; }
static uint8_t* obtained(int item) { return got + item; }
static int32_t get32(const uint8_t* p) { int32_t v; memcpy(&v, p, 4); return v; }
static void put_pack(int32_t item) { memcpy(mem + HERO + 0x1188u, &item, 4); }
static void swaps_suspend(void) { ++swapped; }
static void swaps_resume(void) { --swapped; }
static void log_line(int severity, const char* text) { (void)severity; (void)text; }
typedef struct { char text[16]; } kept_banner;
static void banner_keep(kept_banner* k) { memcpy(k->text, banner_text, sizeof k->text); }
static void banner_put_back(const kept_banner* k) { memcpy(banner_text, k->text, sizeof banner_text); }
/* GiveItem with equip: the pack worn, its bytes set, its banner shown. */
static void give(int32_t item, int32_t equip) {
    assert(item == ITEM_THRUSTER_PACK && equip == 1 && swapped == 1);
    own[item] = got[item] = 1;
    put_pack(item);
    strcpy(banner_text, "Thruster");
    ++gives;
}
static void (*s_item_give)(int32_t, int32_t) = give;
#include "thruster_worn.inc"

int main(void) {
    // The Thruster-Pack had, the Heli-Pack worn and not had: the Thruster-Pack goes on, once.
    own[ITEM_THRUSTER_PACK] = 1;
    put_pack(ITEM_HELI_PACK);
    thruster_worn();
    assert(gives == 1 && get32(mem + HERO + 0x1188u) == ITEM_THRUSTER_PACK);
    assert(!own[ITEM_HELI_PACK] && got[ITEM_THRUSTER_PACK] == 0 && strcmp(banner_text, "kept") == 0);
    assert(swapped == 0);

    // The game puts the Heli-Pack back (the Hydro-Pack's swap back): again after a short wait.
    put_pack(ITEM_HELI_PACK);
    for (int i = 0; i < THRUSTER_WORN_WAIT; ++i) thruster_worn();
    assert(gives == 1);
    thruster_worn();
    assert(gives == 2);

    // Clank playing, the Heli-Pack had, or the Hydro-Pack worn: nothing.
    s_thruster_wait = 0;
    put_pack(ITEM_HELI_PACK);
    mem[CLANK] = 1;
    thruster_worn();
    mem[CLANK] = 0;
    own[ITEM_HELI_PACK] = 1;
    thruster_worn();
    own[ITEM_HELI_PACK] = 0;
    put_pack(ITEM_HYDRO_PACK);
    thruster_worn();
    active = 0;
    put_pack(ITEM_HELI_PACK);
    thruster_worn();
    assert(gives == 2);
    return 0;
}
