/* SPDX-License-Identifier: MIT

 * Render-only RAC2 randomized rewards. Native collection and vendor purchases remain untouched.

 * All calibration is immutable; there are no test controls or save-data dependencies here. */
#ifndef RAC2_REWARD_MODELS_H
#define RAC2_REWARD_MODELS_H
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "openrac/openrac_mod.h"
#include "reward_store.h"

typedef struct {
    const char* path;
    int cls, icon;
    float center[3], scale;
    int value, is_item;
} RMItem;

typedef struct {
    float x, y, z, size, pitch, yaw, roll, px, py, pz, spin;
} RMAdjustment;

typedef struct {
    int level, cls, uid, kind, key, profile;
} RMSite;

#include "calibration.inc"
typedef int (*RMResolve)(void*, int kind, int level, int key);
typedef uint32_t (*RMAddress)(void*, uint32_t);

static struct {
    const openrac_api* api;
    openrac_mod* mod;
    void* context;
    RMResolve resolve;
    RMAddress address;
    int enabled, ready, menu_item, menu_custom, asset_warning, active;
    unsigned loads, frames;
    int handles[3][102];
    unsigned char overridden[4096];
    void (*preview)(void);
    void (*draw)(void);
} rm;

static int rm_fits(uint32_t at, uint32_t size) {
    return at > 0 && at <= 0x2000000u - size;
}

static uint32_t rm_addr(uint32_t at) {
    return rm.address(rm.context, at);
}

static int32_t rm_read(uint32_t at) {
    int32_t v = 0;

    if (rm_fits(at, 4)) {
        memcpy(&v, rm.api->memory + at, 4);
    }

    return v;
}

static void rm_write(uint32_t at, int32_t value) {
    if (rm_fits(at, 4)) {
        memcpy(rm.api->memory + at, &value, 4);
    }
}

static int rm_game_item(int value) {
    unsigned i;

    for (i = 1; i < 102; ++i) {
        if (rm_items[i].is_item && rm_items[i].value == value) {
            return (int)i;
        }
    }

    return -1;
}

static int rm_ap_item(int id) {
    unsigned i;

    for (i = 0; i < sizeof rm_ap_items / sizeof rm_ap_items[0]; ++i) {
        if (rm_ap_items[i].ap == id) {
            return rm_ap_items[i].catalog;
        }
    }

    return -1;
}

static void rm_clear_menu(void) {
    openrac_moby_model m;
    memset(&m, 0, sizeof m);
    m.size = sizeof m;
    m.model = -1;
    rm.api->moby_model_class(rm.mod, 3291, OPENRAC_MODEL_MENU, &m);
    rm.menu_custom = 0;
}

static int rm_vendor_item(void) {
    uint32_t root = rm_addr(0x21F240u);
    int c, n;
    int32_t row[6];

    if (!rm.enabled || rm_read(rm_addr(0x1A8BB0u)) != 5 || rm_read(root + 0x50) != 0) {
        return -1;
    }

    c = rm_read(root + 0x80);
    n = rm_read(root + 0x740);

    if (c < 0 || c >= n || n > 64) {
        return -1;
    }

    memcpy(row, rm.api->memory + root + 0x140 + c * 0x18, sizeof row);
    /* A row's +0x10 is the game's mark of a Gadgetron special weapon the player owns (12, 14, 17,
     * 18, 53; shop_mark_item_owned): its slot is still for sale, as a slot, so it is not looked at. */
    return row[1] == 0 && row[5] == 0
               ? rm.resolve(rm.context, rm_read(root + 0x744) ? 5 : 4, -1, row[0])
               : -1;
}

static void rm_rotation(float* r, float x, float y, float z) {
    float cx = cosf(x), sx = sinf(x), cy = cosf(y), sy = sinf(y), cz = cosf(z), sz = sinf(z);
    r[0] = cz * cy;
    r[1] = sz * cy;
    r[2] = -sy;
    r[3] = cz * sy * sx - sz * cx;
    r[4] = sz * sy * sx + cz * cx;
    r[5] = cy * sx;
    r[6] = cz * sy * cx + sz * sx;
    r[7] = sz * sy * cx - cz * sx;
    r[8] = cy * cx;
}

static int rm_handle(int item, int profile) {
    int variant = (profile == 6 || profile == 7) ? 1 : 0;
    const char* path = rm_items[item].path;
    char full[256];

    /* In the vendors the Bomb and Decoy Gloves (and their Mega forms) hold the vendor's pose. */
    if ((profile == 0 || profile == 1) && (rm_items[item].cls == 192 || rm_items[item].cls == 562)) {
        variant = 2;
        path = rm_items[item].cls == 192 ? "bomb-glove-vendor.glb" : "decoy-glove-vendor.glb";
    }

    if (variant) {
        if (item == 6) {
            path = "apartment-swingshot.glb";
        }

        if (item == 7) {
            path = "apartment-boots-173-pair.glb";
        }

        if (item == 8) {
            path = "apartment-boots-195-pair.glb";
        }

        if (item == 16) {
            path = "apartment-boots-3696-pair.glb";
        }
    }

    if (rm.handles[variant][item] >= 0) {
        return rm.handles[variant][item];
    }

    if (rm.handles[variant][item] == -2) {
        return variant == 2 ? rm_handle(item, 2) : -1;
    }

    snprintf(full, sizeof full, "reward-models/%s", path);
    rm.handles[variant][item] = rm.api->model_create(rm.mod, full);

    if (rm.handles[variant][item] < 0) {
        rm.handles[variant][item] = -2;

        /* Models generated before the posed gloves: the gloves' own model. */
        if (variant == 2) {
            return rm_handle(item, 2);
        }

        if (!rm.asset_warning) {
            rm.asset_warning = 1;
            rm.api->log(
                rm.mod,
                OPENRAC_LOG_WARN,
                "Reward models not prepared: run ui/tools/reward_models/generate.py with your "
                "extracted RAC2 data (the mod's README says how), then reload the mod. Original "
                "models remain visible."
            );
        }

        return -1;
    }

    return rm.handles[variant][item];
}

static void rm_matrix(openrac_moby_model* out, int item, int profile, const openrac_moby* native) {
    const RMItem* model = &rm_items[item];
    const RMAdjustment* a = &rm_adjustments[profile][item];
    float r[9], n[9],
        scale = model->scale * a->size, offset[3] = {a->x, a->y, a->z},
        center[3] = {model->center[0] + a->px, model->center[1] + a->py, model->center[2] + a->pz};
    float d = 0.01745329251994329577f;
    int col, row, k;
    memset(out, 0, sizeof *out);
    out->size = sizeof *out;
    out->model = rm_handle(item, profile);
    out->matrix[15] = 1;
    rm_rotation(r, a->pitch * d, a->yaw * d, a->roll * d + (a->spin ? rm.frames * .012f : 0));

    if (native) {
        float carrier = .02348901704f;
        scale *= 5.f / 80.f;

        if (profile == 3) {
            carrier = 1;
            scale = model->scale * a->size * 1.5f / 80.f;
        }


        for (k = 0; k < 3; ++k) {
            offset[k] *= carrier;
        }

        scale *= carrier;
        rm_rotation(n, native->rotation[0], native->rotation[1], native->rotation[2]);
        /* Cancel the carrier's native rotation/scale in the draw matrix, preserving all native

   * movement, bobbing, collision and pickup behavior. No writes to the native object. */

        for (col = 0; col < 3; ++col) {
            for (row = 0; row < 3; ++row) {
                float v = 0;

                for (k = 0; k < 3; ++k) {
                    v += n[row * 3 + k] * r[col * 3 + k];
                }

                out->matrix[col * 4 + row] = v * scale / native->scale;
            }
        }

        for (row = 0; row < 3; ++row) {
            float v = 0;

            for (k = 0; k < 3; ++k) {
                v += n[row * 3 + k] * offset[k];
            }

            out->matrix[12 + row] = v / native->scale;
        }
    } else {
        for (col = 0; col < 3; ++col) {
            for (row = 0; row < 3; ++row) {
                out->matrix[col * 4 + row] = r[col * 3 + row] * scale;
            }
        }

        for (row = 0; row < 3; ++row) {
            out->matrix[12 + row] = offset[row];
        }
    }

    for (row = 0; row < 3; ++row) {
        for (col = 0; col < 3; ++col) {
            out->matrix[12 + row] -= out->matrix[col * 4 + row] * center[col];
        }
    }
}

/* An item's weapon record (the game's table, by its sub-id): its icon at +0x3C, its colour at +4, its
 * vendor model at +0x14. 0 when it is not in memory. */
static uint32_t rm_record(int id) {
    uint32_t subid = rm_addr(0x139568u) + (uint32_t)id, record;

    if (id < 0 || id >= 56 || !rm_fits(subid, 1)) {
        return 0;
    }

    record = rm_addr(0x239BA0u) + rm.api->memory[subid] * 0xE0u;
    return rm_fits(record, 0xE0) ? record : 0;
}

static void rm_preview(void) {
    int item = rm_vendor_item();
    uint32_t root = rm_addr(0x21F240u), entry;
    int32_t row[6];
    rm_clear_menu();
    rm.menu_item = item;

    if (item < 0 || item >= 102) {
        rm.preview();
        return;
    }

    entry = root + 0x140 + rm_read(root + 0x80) * 0x18;
    memcpy(row, rm.api->memory + entry, sizeof row);

    /* Every reward, a weapon too, is the mod's model with its tuned adjustment (profile 0 or 1), in
     * the vendor's preview of the game's ammunition model (class 3291): the game's own preview of
     * some weapons (the Pulse Rifle) is too large for the vendor's window. */
    if (rm_handle(item, rm_read(root + 0x744) ? 1 : 0) < 0) {
        rm.preview();
        return;
    }

    rm_write(entry + 4, 1);
    rm.preview();
    rm.menu_custom = 1;
    memcpy(rm.api->memory + entry, row, sizeof row);
}

/* Borrow the Help menu Moves artwork for the foreign-item icon during this draw only. */
static uint16_t rm_u16(uint32_t at) {
    uint16_t v = 0;

    if (rm_fits(at, 2)) {
        memcpy(&v, rm.api->memory + at, 2);
    }

    return v;
}

static uint32_t rm_moves_alias(unsigned char* saved) {
    uint32_t icons = (uint32_t)rm_read(rm_addr(0x1B188Cu)), alias = 0, source = 0;
    unsigned i;

    for (i = 0; icons >= 0x10000 && i < 4096 && rm_fits(icons + i * 8, 8); ++i) {
        uint32_t at = icons + i * 8;
        uint16_t key = rm_u16(at);

        if (key == 65535) {
            break;
        }

        if (key == 60073) {
            alias = at;
        }

        if (key == 59802 && rm_u16(at + 2) > 12) {
            source = at;
        }
    }

    if (alias && source) {
        uint16_t count = 1, first = (uint16_t)(rm_u16(source + 4) + 12);
        memcpy(saved, rm.api->memory + alias, 8);
        memcpy(rm.api->memory + alias + 2, &count, 2);
        memcpy(rm.api->memory + alias + 4, &first, 2);
        rm.api->memory[alias + 6] = rm.api->memory[alias + 7] = 0;
        return alias;
    }

    return 0;
}

#define RM_RECORD_HEAD 0x40 /* a record's bytes the list's icons read: its colour (+4), its icon (+0x3C) */

/* Whether a row of the vendor's list other than `skip` draws from `record`. */
static int rm_record_drawn(uint32_t root, int n, uint32_t record, int skip) {
    int j;

    for (j = 0; j < n; ++j) {
        if (j != skip && rm_record(rm_read(root + 0x140 + j * 0x18)) == record) {
            return 1;
        }
    }

    return 0;
}

/* An item that can carry a slot's reward icon for one draw: one whose record no row draws and no
 * record changed for this draw is, and not one the list colours by its own rule (12, 14, 17, 18,
 * 53). -1 when there is none. */
static int rm_carrier(uint32_t root, int n, const uint32_t* changed, int count) {
    int id, k;

    for (id = 1; id < 56; ++id) {
        uint32_t record = rm_record(id);
        int taken = !record || id == 12 || id == 14 || id == 17 || id == 18 || id == 53
                    || rm_record_drawn(root, n, record, -1);

        for (k = 0; k < count && !taken; ++k) {
            taken = changed[k] == record;
        }

        if (!taken) {
            return id;
        }
    }

    return -1;
}

/* The list draws each row's icon and colour from its item's record. A slot's row shows its reward's
 * icon: its weapon's record has it for this draw. That record can be another row's too, the slot
 * weapon's ammunition: then the slot's row draws from a carrier's record (rm_carrier) for this draw,
 * with the reward's icon and the slot weapon's colour, and the ammunition keeps its own icon. */
static void rm_draw(void) {
    static unsigned char saved[64][RM_RECORD_HEAD];
    uint32_t root = rm_addr(0x21F240u);
    uint32_t changed[64], rows[64];
    int32_t ids[64];
    int count = 0, moved = 0, n = rm_read(root + 0x740), i;
    unsigned char alias_saved[8];
    uint32_t alias = 0;

    if (!rm.enabled || rm_read(rm_addr(0x1A8BB0u)) != 5 || rm_read(root + 0x50) != 0 || n < 0
        || n > 64) {
        rm.draw();
        return;
    }

    for (i = 0; i < n && count < 64; ++i) {
        uint32_t at = root + 0x140 + i * 0x18, record, target;
        int key = rm_read(at), item, k, duplicate = 0;
        uint16_t icon;

        if (key < 0 || key >= 56 || rm_read(at + 4) != 0 || rm_read(at + 20) != 0) {
            continue;
        }

        item = rm.resolve(rm.context, rm_read(root + 0x744) ? 5 : 4, -1, key);
        record = rm_record(key);

        if (item < 0 || item >= 102 || !record) {
            continue;
        }

        target = record;

        if (rm_record_drawn(root, n, record, i)) {
            int carrier = rm_carrier(root, n, changed, count);

            if (carrier < 0) {
                continue;
            }

            target = rm_record(carrier);
            rows[moved] = at;
            ids[moved++] = key;
            rm_write(at, carrier);
        }

        for (k = 0; k < count; ++k) {
            duplicate |= changed[k] == target;
        }

        if (duplicate) {
            continue;
        }

        changed[count] = target;
        memcpy(saved[count++], rm.api->memory + target, RM_RECORD_HEAD);
        /* The slot weapon's colour, as the list gives it (its own rule for 12, 14, 17, 18, 53). */
        rm.api->memory[target + 4] = rm.api->memory[record + 4] == 1
                                             && (key == 12 || key == 14 || key == 17 || key == 18
                                                 || key == 53)
                                         ? 2
                                         : rm.api->memory[record + 4];
        icon = (uint16_t)rm_items[item].icon;
        memcpy(rm.api->memory + target + 0x3C, &icon, 2);
    }

    alias = rm_moves_alias(alias_saved);
    rm.draw();

    for (i = count - 1; i >= 0; --i) {
        memcpy(rm.api->memory + changed[i], saved[i], RM_RECORD_HEAD);
    }

    for (i = 0; i < moved; ++i) {
        rm_write(rows[i], ids[i]);
    }

    if (alias) {
        memcpy(rm.api->memory + alias, alias_saved, 8);
    }
}

static void rm_boundary(void* user, uint32_t phase) {
    openrac_play_status st;
    static openrac_moby objects[4096];
    static unsigned char seen[4096];
    int count, i;
    uint32_t base;
    (void)user;
    (void)phase;
    if (!rm.enabled) {
        if (rm.menu_custom) {
            rm_clear_menu();
        }
        if (rm.active) {
            openrac_moby_model clear;
            memset(&clear, 0, sizeof clear);
            clear.size = sizeof clear;
            clear.model = -1;
            for (i = 0; i < 4096; ++i) {
                if (rm.overridden[i]) {
                    rm.api->moby_model_slot(rm.mod, i, &clear);
                }
            }
            memset(rm.overridden, 0, sizeof rm.overridden);
            rm.active = 0;
        }
        return;
    }
    rm.active = 1;
    memset(&st, 0, sizeof st);
    st.size = sizeof st;

    if (rm.api->play_status(&st) != 0) {
        return;
    }

    ++rm.frames;

    if (st.loads != rm.loads) {
        rm.loads = st.loads;
        memset(rm.handles, 0xff, sizeof rm.handles);
        memset(rm.overridden, 0, sizeof rm.overridden);
        rm.menu_custom = 0;
    }

    if (rm.menu_custom) {
        int item = rm_vendor_item();

        if (item < 0 || item != rm.menu_item) {
            rm_clear_menu();
        } else {
            openrac_moby_model m;
            rm_matrix(&m, item, rm_read(rm_addr(0x21F240u) + 0x744) ? 1 : 0, NULL);

            if (m.model >= 0) {
                rm.api->moby_model_class(rm.mod, 3291, OPENRAC_MODEL_MENU, &m);
            }
        }
    }

    memset(seen, 0, sizeof seen);

    for (i = 0; i < 4096; ++i) {
        objects[i].size = sizeof objects[i];
    }

    count = rm.api->moby_list(objects, 4096);

    if (count > 4096) {
        count = 4096;
    }

    base = (uint32_t)rm_read(rm_addr(0x1B1B5Cu));

    for (i = 0; i < count; ++i) {
        openrac_moby* o = &objects[i];
        int profile = -1, kind = -1, key = -1, item, duplicate = 0;
        uint32_t p, vars;
        unsigned s;

        if ((st.phase != OPENRAC_PLAY_PLAYING && st.phase != OPENRAC_PLAY_MENU)
            || o->slot < 0 || o->slot >= 4096 || fabsf(o->scale) < 1e-8f || o->state >= 0x80) {
            continue;
        }

        p = base + (uint32_t)o->slot * 0x100;

        if (!rm_fits(p, 0x100)) {
            continue;
        }

        vars = (uint32_t)rm_read(p + 0x68);

        if (o->oclass == 1134 && rm_fits(vars, 4)) {
            kind = 3;
            key = rm_read(vars) + st.level * 4;
            profile = 2;
        }

        if (o->oclass == 4716 && (st.level == 5 || st.level == 10 || st.level == 15)) {
            kind = 3;
            key = st.level * 4;
            profile = 3;
        }

        if (o->oclass == 4548 && rm_fits(vars, 4)) {
            kind = 8;
            key = rm_read(vars);
            profile = 4;
        }

        for (s = 0; s < sizeof rm_sites / sizeof rm_sites[0]; ++s) {
            const RMSite* site = &rm_sites[s];

            if (site->level == st.level && site->cls == o->oclass && site->uid == o->key) {
                kind = site->kind;
                key = site->key;
                profile = site->profile;
                duplicate = site->cls == 3544 && site->uid == 476;
                break;
            }
        }

        if (profile < 0) {
            continue;
        }

        item = rm.resolve(rm.context, kind, st.level, key);

        if (item < 0 || item >= 102) {
            continue;
        }
        /* A Platinum Bolt reward at a native bolt keeps the original model, movement and effects. */

        if (item == 18 && (profile == 2 || profile == 3)) {
            continue;
        }

        /* A Nanotech Boost reward at a Nanotech pickup keeps the pickup's own mesh and size. */
        if (item == 19 && profile == 4) {
            continue;
        }

        {
            openrac_moby_model m;
            openrac_moby still = *o;

            /* Clank's apartment and Tabora's OmniWrench 10000 case: the displays were tuned on a
             * pickup with no turn of its own (the Swingshot's stands at -85 degrees in the level):
             * it is given none, as there. */
            if ((profile == 6 || profile == 7 || profile == 8) && rm.api->moby_pose) {
                still.rotation[0] = still.rotation[1] = still.rotation[2] = 0;
                rm.api->moby_pose(rm.mod, o->slot, &still);
            }

            rm_matrix(&m, item, profile, &still);


            if (m.model < 0) {
                continue;
            }

            if (duplicate) {
                memset(m.matrix, 0, sizeof m.matrix);
                m.matrix[15] = 1;
            }

            if (rm.api->moby_model_slot(rm.mod, o->slot, &m) == 0) {
                seen[o->slot] = 1;
            }
        }
    }

    for (i = 0; i < 4096; ++i) {
        if (rm.overridden[i] && !seen[i]) {
            openrac_moby_model m;
            memset(&m, 0, sizeof m);
            m.size = sizeof m;
            m.model = -1;
            rm.api->moby_model_slot(rm.mod, i, &m);
        }
    }

    memcpy(rm.overridden, seen, sizeof seen);
}

/* An update of the mod replaces its folder and the reward-models the player generated in it: keep
 * a copy of them in the mod's data folder, and copy them back when they are gone. */
static void rm_keep(void) {
    char mod[1000], models[1024], store[1024], previous[1024];
    const char* data;
    int result;

    if (rm.api->size < offsetof(openrac_api, data_dir) + sizeof rm.api->data_dir
        || !rm.api->data_dir || !(data = rm.api->data_dir(rm.mod)) || rs_mod_dir(mod, sizeof mod)
        || snprintf(store, sizeof store, "%s/reward-models", data) >= (int)sizeof store) {
        return;
    }

    snprintf(models, sizeof models, "%s/reward-models", mod);

    if (rs_previous_dir(mod, previous, sizeof previous - 16) == 0) {
        strcat(previous, "/reward-models");
    } else {
        previous[0] = 0;
    }

    result = rs_sync(models, store, previous[0] ? previous : NULL);

    if (result == RS_SAVED) {
        rm.api->log(
            rm.mod, OPENRAC_LOG_INFO, "Reward models kept in the mod's data folder for its updates."
        );
    } else if (result == RS_RESTORED) {
        rm.api->log(
            rm.mod, OPENRAC_LOG_INFO, "Reward models restored after the mod's update."
        );
    } else if (result < 0) {
        rm.api->log(
            rm.mod, OPENRAC_LOG_WARN,
            "Reward models could not be copied to or from the mod's data folder."
        );
    }
}

static int rm_install(
    const openrac_api* api, openrac_mod* mod, void* context, RMResolve resolve, RMAddress address
) {
    memset(&rm, 0, sizeof rm);
    rm.api = api;
    rm.mod = mod;
    rm.context = context;
    rm.resolve = resolve;
    rm.address = address;
    rm.menu_item = -1;
    rm.loads = ~0u;
    memset(rm.handles, 0xff, sizeof rm.handles);

    if (api->size < offsetof(openrac_api, moby_model_class) + sizeof api->moby_model_class
        || !api->model_create || !api->moby_model_slot || !api->moby_model_class
        || !api->on_tick_boundary) {
        return 1;
    }

    if (api->hook(mod, "rac2.vendor.preview", "void()", (void*)rm_preview, (void**)&rm.preview) != 0
        || api->hook(mod, "rac2.vendor.draw_list", "void()", (void*)rm_draw, (void**)&rm.draw)
               != 0) {
        return 1;
    }

    if (api->on_tick_boundary(mod, rm_boundary, NULL) != 0) {
        return 1;
    }

    rm_keep();
    rm.ready = 1;
    return 0;
}
#endif
