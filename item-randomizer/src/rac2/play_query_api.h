/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * OpenRAC's gameplay queries (mod interface 1.40, openrac_api.on_play_query), usable with the
 * older headers the mods pin (sdk.lock): the interface's fields after 1.34's, in its order, then
 * on_play_query. With 1.40 headers the SDK's own are used. A port older than 1.40 has none, and
 * the tweaks that need them stay off (rac2_tweaks.inc).
 */
#ifndef ITEM_RANDOMIZER_PLAY_QUERY_API_H
#define ITEM_RANDOMIZER_PLAY_QUERY_API_H

#include <stddef.h>

#include "openrac/openrac_mod.h"

#if OPENRAC_MOD_API_MINOR < 40
#define OPENRAC_PLAY_QUERY_CHALLENGE_AVAILABLE (1u << 0)
#define OPENRAC_PLAY_QUERY_ITEM_RESPAWN (1u << 1)
#define OPENRAC_PLAY_QUERY_REVISIT_BOLTS (1u << 2)
#define OPENRAC_PLAY_QUERY_REVISIT_XP (1u << 3)

typedef struct openrac_play_query {
    uint32_t size;
    uint32_t kind;
    int32_t level;
    openrac_gaddr subject;
    int32_t index;
    int32_t original;
    int32_t alternate;
    int32_t value;
} openrac_play_query;

typedef void (*openrac_play_query_fn)(void* user, openrac_play_query* query);

#if OPENRAC_MOD_API_MINOR != 34
#error "play_query_api.h knows the interface from 1.34 on: update its padding"
#endif
typedef struct play_query_api {
    openrac_api base;
    /* moby_material_class (1.35) .. menu_option_set (1.39): 19 functions (offsetof on_play_query
     * is 1816 in the 1.40 header, sizeof the 1.34 interface 1664). */
    void (*added[19])(void);
    int (*on_play_query)(openrac_mod* mod, uint32_t kinds, openrac_play_query_fn fn, void* user);
} play_query_api;
/* Where the 1.40 header has it: a wrong count calls another of the port's functions. */
_Static_assert(offsetof(play_query_api, on_play_query) == 1816, "on_play_query's offset in 1.40");
#else
typedef openrac_api play_query_api;
#endif

/* The port's on_play_query, or null for a port before 1.40. */
static inline const play_query_api* play_query_host(const openrac_api* api) {
    if (api->api_minor < 40
        || api->size < offsetof(play_query_api, on_play_query) + sizeof(void*)) {
        return NULL;
    }
    const play_query_api* out = (const play_query_api*)api;
    return out->on_play_query != NULL ? out : NULL;
}

#endif /* ITEM_RANDOMIZER_PLAY_QUERY_API_H */
