/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/reward_models/reward_models.h"
static unsigned char memory[0x2000000];
static int result_item = 0, level = 3, slot_calls, clears, preview_calls, preview_item,
           preview_ammo, preview_model;
static int drawn_icon[4], drawn_color[4];
static int missing_assets, warnings, status_calls, list_calls;

static void log_message(openrac_mod* m, int level, const char* text) {
    (void)m;
    (void)level;
    assert(strstr(text, "generate.py"));
    ++warnings;
}

static openrac_moby object;
static openrac_moby_model captured;

static uint32_t identity(void* context, uint32_t a) {
    (void)context;
    return a;
}

static int resolve(void* context, int kind, int planet, int key) {
    (void)context;
    (void)kind;
    (void)planet;
    (void)key;
    return result_item;
}

static int status(openrac_play_status* s) {
    ++status_calls;
    s->phase = OPENRAC_PLAY_PLAYING;
    s->level = level;
    s->loads = 1;
    return 0;
}

static int list(openrac_moby* out, int size) {
    ++list_calls;
    assert(size >= 1);
    out[0] = object;
    return 1;
}

static int model(openrac_mod* m, const char* path) {
    (void)m;
    assert(strstr(path, "reward-models/") == path);
    return missing_assets ? -1 : 7;
}

static int slot(openrac_mod* m, int index, const openrac_moby_model* value) {
    (void)m;
    assert(index == 0);

    if (value->model < 0) {
        ++clears;
    } else {
        ++slot_calls;
        captured = *value;
    }

    return 0;
}

static int class_model(openrac_mod* m, int cls, uint32_t scope, const openrac_moby_model* value) {
    (void)m;
    (void)value;
    assert(cls == 3291 && scope == OPENRAC_MODEL_MENU);
    return 0;
}

static void preview(void) {
    ++preview_calls;
    preview_item = rm_read(0x21F240 + 0x140);
    preview_ammo = rm_read(0x21F240 + 0x144);
    preview_model = rm_read(0x21F240 + 0x148);
}

/* As the game's list draws: each row's icon and colour from its item's record. */
static void draw(void) {
    int i;

    for (i = 0; i < 4 && i < rm_read(0x21F240 + 0x740); ++i) {
        uint32_t record = rm_record(rm_read(0x21F240 + 0x140 + i * 0x18));
        uint16_t icon;
        memcpy(&icon, memory + record + 0x3C, 2);
        drawn_icon[i] = icon;
        drawn_color[i] = memory[record + 4];
    }
}

static int hook(openrac_mod* m, const char* name, const char* sig, void* fn, void** original) {
    (void)m;
    (void)sig;
    (void)fn;

    if (strstr(name, "preview")) {
        *original = (void*)preview;
    } else {
        *original = (void*)draw;
    }

    return 0;
}

static int boundary(openrac_mod* m, openrac_tick_boundary_fn fn, void* user) {
    (void)m;
    (void)fn;
    (void)user;
    return 0;
}

int main(void) {
    openrac_api api;
    openrac_moby_model a, b;
    unsigned i;
    int before;
    memset(&api, 0, sizeof api);
    api.size = sizeof api;
    api.memory = memory;
    api.play_status = status;
    api.moby_list = list;
    api.model_create = model;
    api.moby_model_slot = slot;
    api.moby_model_class = class_model;
    api.hook = hook;
    api.on_tick_boundary = boundary;
    api.log = log_message;
    assert(rm_install(&api, NULL, NULL, resolve, identity) == 0);
    memset(&object, 0, sizeof object);
    object.slot = 0;
    object.key = 427;
    object.oclass = 3543;
    object.scale = .02348901704f;
    rm_write(0x1B1B5C, 0x500000);
    rm_write(0x500068, 0x510000);
    /* Off: no replacement or gameplay mutation. On: Swingshot and Grindboots have independent calibration. */
    rm_boundary(NULL, 0);
    assert(slot_calls == 0 && status_calls == 0 && list_calls == 0);
    rm.enabled = 1;
    rm_boundary(NULL, 0);
    assert(slot_calls == 1);
    a = captured;
    object.key = 472;
    object.oclass = 3544;
    rm_boundary(NULL, 0);
    assert(slot_calls == 2);
    b = captured;
    assert(memcmp(a.matrix, b.matrix, sizeof a.matrix) != 0);
    /* The duplicate original boot is suppressed only through its draw matrix. */
    object.key = 476;
    rm_boundary(NULL, 0);

    for (i = 0; i < 15; ++i) {
        assert(captured.matrix[i] == 0);
    }

    assert(captured.matrix[15] == 1);
    before = clears;
    rm.enabled = 0;
    rm_boundary(NULL, 0);
    assert(clears == before + 1);
    {
        const int statuses = status_calls, lists = list_calls;
        rm_boundary(NULL, 0);
        assert(clears == before + 1 && status_calls == statuses && list_calls == lists);
    }
    /* Native Platinum Bolt rewards keep their unmodified original; other rewards override them. */
    rm.enabled = 1;
    object.oclass = 1134;
    object.key = 2;
    level = 1;
    rm_write(0x510000, 1);
    result_item = 18;
    before = slot_calls;
    rm_boundary(NULL, 0);
    assert(slot_calls == before);
    result_item = 10;
    rm_boundary(NULL, 0);
    assert(slot_calls == before + 1);
    result_item = -1;
    before = clears;
    rm_boundary(NULL, 0);
    assert(clears == before + 1);
    /* Same desired world pose regardless of the carrier's native rotation/scale. */
    result_item = 10;
    object.scale = .21f;
    object.rotation[0] = .3f;
    object.rotation[1] = -.5f;
    object.rotation[2] = .8f;
    rm_matrix(&a, 10, 5, &object);
    {
        float rotation[9];
        rm_rotation(rotation, .3f, -.5f, .8f);
        object.scale = .02348901704f;
        memset(object.rotation, 0, sizeof object.rotation);
        rm_matrix(&b, 10, 5, &object);

        for (int col = 0; col < 3; ++col) {
            for (int row = 0; row < 3; ++row) {
                float v = 0;

                for (int k = 0; k < 3; ++k) {
                    v += rotation[k * 3 + row] * a.matrix[col * 4 + k] * .21f;
                }

                assert(fabsf(v - b.matrix[col * 4 + row] * .02348901704f) < .0001f);
            }
        }
    }
    /* Weapon records: item i's is record i (the game's sub-id table), its vendor model 1000 + i,
     * its icon 500 + i, its colour 1. */
    for (i = 0; i < 56; ++i) {
        memory[0x139568 + i] = (unsigned char)i;
        rm_write(0x239BA0 + i * 0xE0 + 0x14, 1000 + (int)i);
        memory[0x239BA0 + i * 0xE0 + 0x3C] = (unsigned char)(500 + i);
        memory[0x239BA0 + i * 0xE0 + 0x3D] = (unsigned char)((500 + i) >> 8);
        memory[0x239BA0 + i * 0xE0 + 4] = 1;
    }
    /* A reward weapon is the mod's model too, with its adjustment, in the preview of the ammunition
     * model; the row is the slot weapon's again at once (its price, purchase and texts). */
    rm_write(0x1A8BB0, 5);
    rm_write(0x21F240 + 0x740, 1);
    rm_write(0x21F240 + 0x80, 0);
    rm_write(0x21F240 + 0x140, 30);
    rm_write(0x21F240 + 0x144, 0);
    rm_write(0x21F240 + 0x148, 1030);
    result_item = 28;
    rm_preview();
    assert(preview_item == 30 && preview_ammo == 1 && preview_model == 1030 && rm.menu_custom);
    assert(rm_read(0x21F240 + 0x140) == 30 && rm_read(0x21F240 + 0x144) == 0
           && rm_read(0x21F240 + 0x148) == 1030);
    result_item = 0;
    rm_preview();
    assert(preview_ammo == 1 && rm_read(0x21F240 + 0x144) == 0 && rm.menu_custom);
    rm.enabled = 0;
    rm_preview();
    assert(preview_item == 30 && preview_ammo == 0 && !rm.menu_custom);
    /* Missing local assets retain the original vendor and emit one setup message. */
    rm.enabled = 1;
    result_item = 0;
    missing_assets = 1;
    memset(rm.handles, 0xff, sizeof rm.handles);
    rm.asset_warning = 0;
    rm_preview();
    assert(!rm.menu_custom && preview_ammo == 0 && warnings == 1);
    rm_preview();
    assert(warnings == 1);
    missing_assets = 0;
    /* The list's icons: a slot's row shows its reward's icon. Alone, from its weapon's record. */
    result_item = 97;
    rm_write(0x21F240 + 0x140, 25);
    rm_write(0x21F240 + 0x740, 1);
    rm_draw();
    assert(drawn_icon[0] == rm_items[97].icon && drawn_color[0] == 1);
    /* With its weapon's ammunition in the list (the same record), the slot's row draws from a carrier
     * with the reward's icon and the ammunition keeps its own; all is put back after the draw. */
    rm_write(0x21F240 + 0x140 + 0x18, 25);
    rm_write(0x21F240 + 0x144 + 0x18, 1);
    rm_write(0x21F240 + 0x740, 2);
    memory[0x239BA0 + 1 * 0xE0 + 4] = 0;
    rm_draw();
    assert(drawn_icon[0] == rm_items[97].icon && drawn_color[0] == 1 && drawn_icon[1] == 500 + 25);
    assert(rm_read(0x21F240 + 0x140) == 25 && rm_record(25) == 0x239BA0 + 25 * 0xE0);
    assert(memory[0x239BA0 + 25 * 0xE0 + 0x3C] == (unsigned char)(500 + 25));
    assert(memory[0x239BA0 + 1 * 0xE0 + 0x3C] == (unsigned char)501 && memory[0x239BA0 + 1 * 0xE0 + 4] == 0);
    /* A special-coloured slot weapon (12) keeps the list's colour for it on the carrier. */
    rm_write(0x21F240 + 0x140, 12);
    rm_write(0x21F240 + 0x140 + 0x18, 12);
    rm_draw();
    assert(drawn_icon[0] == rm_items[97].icon && drawn_color[0] == 2 && drawn_icon[1] == 500 + 12);
    rm_write(0x21F240 + 0x740, 0);
    result_item = 0;
    /* Calibrated upgrade inheritance keeps Heavy Lancer independent and all upgraded meshes distinct. */

    for (i = 0; i < 9; ++i) {
        assert(!memcmp(&rm_adjustments[i][44], &rm_adjustments[i][61], sizeof(RMAdjustment)));
        assert(!memcmp(&rm_adjustments[i][44], &rm_adjustments[i][81], sizeof(RMAdjustment)));
    }

    assert(
        fabsf(rm_adjustments[0][101].size - .239999f) < .00001f
    ); /* Vendor catalog remapped: foreign bolt, not Qwark. */
    assert(fabsf(rm_adjustments[0][99].size - .189998f) < .00001f);
    assert(strcmp(rm_items[34].path, rm_items[44].path) != 0);
    assert(strcmp(rm_items[31].path, rm_items[53].path) != 0);
    assert(
        rm_ap_item(201) == 0 && rm_ap_item(301) == 18 && rm_ap_item(402) == 100
        && rm_ap_item(-1) == -1
    );
    puts(
        "Reward models: on/off cleanup, native vendors, independent apartment profiles, pickup "
        "identity, native-bolt fallback, transform cancellation and upgrade calibration passed."
    );
    return 0;
}
