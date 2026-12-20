/* SPDX-License-Identifier: MIT

 * Keeps the player's generated reward models across the mod's updates. An update replaces the
 * mod's folder, and model_create reads only from there, so the mod keeps a copy of the set in its
 * data folder (kept across updates) and copies it back when the mod's own set is gone. */
#ifndef RAC2_REWARD_STORE_H
#define RAC2_REWARD_STORE_H
#include <stddef.h>

enum {
    RS_NOTHING = 0, /* no set on either side, or both already the same */
    RS_SAVED = 1,   /* the mod's set was copied to the data folder */
    RS_RESTORED = 2 /* the data folder's set was copied back to the mod */
};

/* The folder holding the mod's manifest (openrac-mod.json), found from this library's own file.
 * Returns 0, or -1 if it cannot be found or does not fit `size` bytes. */
int rs_mod_dir(char* out, size_t size);

/* The launcher's copy of the mod's folder from before its last update (a sibling `.previous`
 * folder of the mod's), or -1 if `mod` has no parent folder or the path does not fit. */
int rs_previous_dir(const char* mod, char* out, size_t size);

/* Brings the generated set in `models` (the mod's reward-models folder) and `store` (its copy in
 * the data folder) together. A set is complete when its generated.json is there: the generator
 * writes it last, and so does this. Its files are those its files.txt lists or, for a set made
 * before the generator wrote that list, those in its folder. The mod's set wins when both are
 * complete and differ (it was generated again). When neither has a set, the one in `previous` (the
 * mod's folder before an update; may be NULL) is brought back and kept. Paths are UTF-8. Returns an
 * RS_ value, or -1 if a copy failed (the set it was writing has no generated.json then). */
int rs_sync(const char* models, const char* store, const char* previous);
#endif
