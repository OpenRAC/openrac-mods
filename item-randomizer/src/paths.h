/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The item randomizer's data folder: its remembered seed and its spoiler logs.
 */
#ifndef ITEM_RANDOMIZER_PATHS_H
#define ITEM_RANDOMIZER_PATHS_H

#include <stddef.h>

/* The folder, made when missing: OPENRAC_MOD_DATA_DIR when set, else the folder the port gives
 * the mod (data_dir: mod-data/item-randomizer beside the memory cards; on Android the Files app's
 * OpenRAC > Mod files), else, with a port older than interface 1.11, the launcher's per-user data
 * folder's mods/item-randomizer:
 *   macOS    ~/Library/Application Support/dev.openrac.launcher/mods/item-randomizer
 *   Linux    $XDG_DATA_HOME (or ~/.local/share)/dev.openrac.launcher/mods/item-randomizer
 *   Windows  %LOCALAPPDATA%\dev.openrac.launcher\mods\item-randomizer
 * In the port's folder a seed the old folder remembered is carried over the first time.
 * 0 and the path in out; -1 when there is no home to put it in. */
int rando_data_dir(char* out, size_t size);
/* The port's folder for the mod (api->data_dir), or NULL when the port has none. */
void rando_set_port_dir(const char* dir);
/* dir + the separator + name. */
void rando_join(char* out, size_t size, const char* dir, const char* name);
/* A whole small file into out (terminated, trailing whitespace cut); 0, or -1 when there is none. */
int rando_read_file(const char* path, char* out, size_t size);
/* text into path, replacing it; 0, or -1. */
int rando_write_file(const char* path, const char* text, size_t length);
/* text added to the end of path, made when missing; 0, or -1. */
int rando_append_file(const char* path, const char* text, size_t length);

/* The file of what the player has received, newest last, in the data folder: the whole history. */
#define RANDO_RECEIVED_FILE "received.txt"
/* Its end, as the value the mod's page in the launcher (ui/index.html) reads with storeGet
 * ("received"), in the page's store folder. */
#define RANDO_RECEIVED_STORE "received.json"
/* Going Commando's, apart from Ratchet & Clank's: the page reads it with storeGet ("received-rac2"). */
#define RANDO_RECEIVED_FILE_RAC2 "received-rac2.txt"
#define RANDO_RECEIVED_STORE_RAC2 "received-rac2.json"
/* The most of received.txt's end the stored value holds, in bytes (the launcher's limit is 1 MB). */
#define RANDO_STORE_TAIL (256 * 1024)

/* A reward given: its line added to file in the data folder, and that file's end written to
 * store_name in the page's store folder. A folder that cannot be written loses it, nothing more. */
void rando_note_received(
    const char* file, const char* store_name, const char* code, const char* where, const char* what
);

/* The launcher's store folder for the mod's page, made when missing: OPENRAC_MOD_TOOLS_DIR when set,
 * else <data home>/mod-tools/item-randomizer beside the port's mod-data/item-randomizer. 0, or -1
 * when the port gave the mod no folder. */
int rando_store_dir(char* out, size_t size);
/* store_path rewritten as {"version":1,"lines":"<received.txt's last whole lines>"}, put in place
 * whole; 0, or -1. */
int rando_write_received_store(const char* received_path, const char* store_path);

/* The spoiler log of the seed a game started with, as the value the page reads with storeGet
 * ("spoiler-rac1" or "spoiler-rac2"), in the page's store folder. */
#define RANDO_SPOILER_STORE_RAC1 "spoiler-rac1.json"
#define RANDO_SPOILER_STORE_RAC2 "spoiler-rac2.json"
/* store_path rewritten as {"version":1,"seed":"<code>","text":"<the spoiler log>"}, or with
 * "text":null when text is null (the spoiler_log setting is off), put in place whole; 0, or -1. */
int rando_write_spoiler_store(const char* store_path, const char* code, const char* text);
/* One line of it into out: the time (seconds since 1970), the seed's code, the place and what it
 * gave, tab-separated, ending in a line end; a tab or line end in a field becomes a space. The
 * line's length (what it needed, when that is size or more). */
size_t rando_received_line(
    char* out,
    size_t size,
    long long when,
    const char* code,
    const char* where,
    const char* what
);

#endif /* ITEM_RANDOMIZER_PATHS_H */
