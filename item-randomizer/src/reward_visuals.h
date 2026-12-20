/* SPDX-License-Identifier: GPL-3.0-or-later
 * Mod-owned RAC1 reward definitions. Older SDKs/hosts keep their original model fallbacks. */
#ifndef RANDO_REWARD_VISUALS_H
#define RANDO_REWARD_VISUALS_H
#include "openrac/openrac_mod.h"
#ifdef __cplusplus
extern "C" {
#endif
void rando_visual_init(const openrac_api* api, openrac_mod* mod);
int rando_visual_pack(void);
int rando_visual_other(void);
int rando_visual_vendor(int native_class);
#ifdef __cplusplus
}
#endif
#endif
