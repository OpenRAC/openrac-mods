/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The item randomizer's data folder (paths.h): finding and making the folder, joining a file name
 * onto it, and reading and writing the two small files kept there, seed.txt and the spoiler logs.
 * The folder differs per platform, so the platform-specific parts sit behind the guards below.
 */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L /* setenv, mkdir, rmdir */
#endif
#include "paths.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* The permissions of a folder the mod makes (rwxr-xr-x); Windows has none. */
#define DATA_DIR_MODE 0755

#if defined(_WIN32)
#include <direct.h>
#define SEP '\\'

/* Makes one folder; 0 on success, nonzero when it exists already or cannot be made. */
static int make_dir(const char* p) {
    return _mkdir(p);
}
#else
#include <sys/stat.h>
#define SEP '/'

/* Makes one folder; 0 on success, nonzero when it exists already or cannot be made. */
static int make_dir(const char* p) {
    return mkdir(p, DATA_DIR_MODE);
}
#endif

/* dir, the platform's separator and name, cut to size. */
void rando_join(char* out, size_t size, const char* dir, const char* name) {
    snprintf(out, size, "%s%c%s", dir, SEP, name);
}

/* Each folder of path, made in turn (those there already are kept). */
static void make_dirs(char* path) {
    // The first character is skipped so that a leading separator is not made as a folder.
    for (char* p = path + 1; *p != 0; ++p) {
        // At each separator, the path up to it is a folder to make (either kind on every system).
        if (*p == '/' || *p == '\\') {
            const char c = *p;
            *p = 0;

            // A bare drive letter is no folder to make.
            if (!(p == path + 2 && path[1] == ':')) {
                make_dir(path);
            }

            *p = c;
        }
    }

    make_dir(path);
}

/* The folder the port gave the mod (its data_dir), or empty for none. */
static char s_port_dir[1024];

void rando_set_port_dir(const char* dir) {
    snprintf(s_port_dir, sizeof s_port_dir, "%s", dir != NULL ? dir : "");
}

/* The folder older versions of the mod worked out for themselves into out; 0, or -1 for none. */
static int legacy_dir(char* out, size_t size) {
#if defined(_WIN32)
    const char* base = getenv("LOCALAPPDATA");

    // Without a per-user data folder there is nowhere to put it.
    if (base == NULL || *base == 0) {
        return -1;
    }

    snprintf(out, size, "%s\\dev.openrac.launcher\\mods\\item-randomizer", base);
#elif defined(__APPLE__)
    const char* home = getenv("HOME");

    // Without a home folder there is nowhere to put it.
    if (home == NULL || *home == 0) {
        return -1;
    }

    snprintf(
        out, size, "%s/Library/Application Support/dev.openrac.launcher/mods/item-randomizer", home
    );
#else
    const char* xdg = getenv("XDG_DATA_HOME");
    const char* home = getenv("HOME");

    // XDG_DATA_HOME when set, else the standard ~/.local/share, else nowhere.
    if (xdg != NULL && *xdg != 0) {
        snprintf(out, size, "%s/dev.openrac.launcher/mods/item-randomizer", xdg);
    } else if (home != NULL && *home != 0) {
        snprintf(out, size, "%s/.local/share/dev.openrac.launcher/mods/item-randomizer", home);
    } else {
        return -1;
    }
#endif
    return 0;
}

/* The remembered seeds of the old folder copied into dir, where dir has none yet, so a blank seed
 * setting goes on with the same game after the move. The old folder is left as it is. */
static void carry_seeds(const char* dir) {
    static const char* const names[] = {"seed.txt", "seed-rac2.txt"};
    char old_dir[1024], from[1300], to[1300], text[64];

    // No old folder, nothing to carry.
    if (legacy_dir(old_dir, sizeof old_dir) != 0) {
        return;
    }

    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
        rando_join(from, sizeof from, old_dir, names[i]);
        rando_join(to, sizeof to, dir, names[i]);

        // Only a seed the new folder lacks; one there already is newer.
        if (rando_read_file(to, text, sizeof text) != 0
            && rando_read_file(from, text, sizeof text) == 0) {
            rando_write_file(to, text, strlen(text));
        }
    }
}

/* The mod's data folder into out, made when missing; 0, or -1 when there is no home for it. */
int rando_data_dir(char* out, size_t size) {
    const char* own = getenv("OPENRAC_MOD_DATA_DIR");

    // The environment variable names the folder outright (tests and portable installs use it).
    if (own != NULL && *own != 0) {
        snprintf(out, size, "%s", own);
    } else if (s_port_dir[0] != 0) {
        // The port's folder for the mod: on Android the only one the player can reach (Files app,
        // OpenRAC > Mod files). The port made it.
        snprintf(out, size, "%s", s_port_dir);
        carry_seeds(out);
        return 0;
    } else if (legacy_dir(out, size) != 0) {
        // An older port without data_dir, and no home folder.
        return -1;
    }

    make_dirs(out);
    return 0;
}

/* Reads a whole small file into out, terminated and with trailing line ends and spaces cut; 0,
 * or -1 when the file cannot be opened. Anything past size - 1 bytes is not read. */
int rando_read_file(const char* path, char* out, size_t size) {
    FILE* f = fopen(path, "rb");

    // No file is no remembered text; the caller falls back.
    if (f == NULL) {
        return -1;
    }

    const size_t n = fread(out, 1, size - 1, f);
    fclose(f);
    out[n] = 0;

    // Trailing whitespace (an editor's newline) is not part of the text.
    for (size_t i = n; i > 0 && (out[i - 1] == '\n' || out[i - 1] == '\r' || out[i - 1] == ' ');
         --i) {
        out[i - 1] = 0;
    }

    return 0;
}

/* Writes length bytes of text to path, replacing the file; 0, or -1 when it cannot be written. */
int rando_write_file(const char* path, const char* text, size_t length) {
    FILE* f = fopen(path, "wb");

    // A folder that cannot be written to is reported to the caller, which carries on without.
    if (f == NULL) {
        return -1;
    }

    const size_t n = fwrite(text, 1, length, f);
    return fclose(f) == 0 && n == length ? 0 : -1;
}

/* Adds length bytes of text to the end of path, made when missing; 0, or -1. */
int rando_append_file(const char* path, const char* text, size_t length) {
    FILE* f = fopen(path, "ab");

    // As for a write: the caller carries on without the file.
    if (f == NULL) {
        return -1;
    }

    const size_t n = fwrite(text, 1, length, f);
    return fclose(f) == 0 && n == length ? 0 : -1;
}

/* path without its last folder or file name (a trailing separator first cut); 0, or -1 when it has
 * none to cut. */
static int cut_last(char* path) {
    size_t n = strlen(path);
    while (n > 0 && (path[n - 1] == '/' || path[n - 1] == '\\')) {
        path[--n] = 0;
    }
    while (n > 0 && path[n - 1] != '/' && path[n - 1] != '\\') {
        --n;
    }
    if (n <= 1) {
        return -1;
    }
    path[n - 1] = 0;
    return 0;
}

int rando_store_dir(char* out, size_t size) {
    const char* own = getenv("OPENRAC_MOD_TOOLS_DIR");

    if (own != NULL && *own != 0) {
        snprintf(out, size, "%s", own);
    } else {
        // The port's folder is <data home>/mod-data/<id>: the launcher's store for the mod's page is
        // <data home>/mod-tools/<id> (launcher/core/src/mod_tools.rs, store_dir).
        char home[1024];
        snprintf(home, sizeof home, "%s", s_port_dir);
        if (home[0] == 0 || cut_last(home) != 0 || cut_last(home) != 0) {
            return -1;
        }
        char tools[1100];
        rando_join(tools, sizeof tools, home, "mod-tools");
        rando_join(out, size, tools, "item-randomizer");
    }

    make_dirs(out);
    return 0;
}

#if defined(_WIN32)
int __stdcall MoveFileExA(const char* from, const char* to, unsigned long flags);
#define MOVEFILE_REPLACE_EXISTING 1UL
#define MOVEFILE_WRITE_THROUGH 8UL
#endif

/* from renamed to to, replacing it at once (the launcher never reads half a file); 0, or -1. */
static int replace_file(const char* from, const char* to) {
#if defined(_WIN32)
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) ? 0 : -1;
#else
    return rename(from, to) == 0 ? 0 : -1;
#endif
}

/* text as the inside of a JSON string into out, which holds 2 * strlen(text) + 1 bytes; returns
 * its length. Control characters other than a line end or a tab are left out. */
static size_t json_text(char* out, const char* text) {
    size_t j = 0;
    for (const char* p = text; *p != 0; ++p) {
        const unsigned char c = (unsigned char)*p;
        if (c == '"' || c == '\\') {
            out[j++] = '\\';
            out[j++] = (char)c;
        } else if (c == '\n') {
            out[j++] = '\\';
            out[j++] = 'n';
        } else if (c == '\t') {
            out[j++] = '\\';
            out[j++] = 't';
        } else if (c >= 0x20) {
            out[j++] = (char)c;
        }
    }
    out[j] = 0;
    return j;
}

/* length bytes of json written beside store_path, then put in its place; 0, or -1. */
static int write_store(const char* store_path, const char* json, size_t length) {
    char part[1300];
    snprintf(part, sizeof part, "%s.part", store_path);
    int result = rando_write_file(part, json, length);
    if (result == 0) {
        result = replace_file(part, store_path);
    }
    if (result != 0) {
        remove(part);
    }
    return result;
}

int rando_write_spoiler_store(const char* store_path, const char* code, const char* text) {
    // The code and the text, each escaped, may take twice their length.
    const size_t room = 2 * strlen(code) + (text != NULL ? 2 * strlen(text) : 0) + 64;
    char* json = malloc(room);
    if (json == NULL) {
        return -1;
    }
    size_t j = (size_t)sprintf(json, "{\"version\":1,\"seed\":\"");
    j += json_text(json + j, code);
    if (text != NULL) {
        j += (size_t)sprintf(json + j, "\",\"text\":\"");
        j += json_text(json + j, text);
        j += (size_t)sprintf(json + j, "\"}");
    } else {
        j += (size_t)sprintf(json + j, "\",\"text\":null}");
    }
    const int result = write_store(store_path, json, j);
    free(json);
    return result;
}

int rando_write_received_store(const char* received_path, const char* store_path) {
    FILE* f = fopen(received_path, "rb");
    if (f == NULL) {
        return -1;
    }

    // Only the end of a long history: the launcher takes a stored value of at most 1 MB, and each
    // byte here may take two once escaped.
    long start = 0;
    if (fseek(f, 0, SEEK_END) == 0) {
        const long end = ftell(f);
        start = end > RANDO_STORE_TAIL ? end - RANDO_STORE_TAIL : 0;
    }
    fseek(f, start, SEEK_SET);
    char* text = malloc(RANDO_STORE_TAIL + 1);
    if (text == NULL) {
        fclose(f);
        return -1;
    }
    size_t n = fread(text, 1, RANDO_STORE_TAIL, f);
    fclose(f);
    text[n] = 0;

    // A cut in the middle of a line starts after that line.
    const char* from = text;
    if (start > 0) {
        const char* nl = strchr(text, '\n');
        from = nl != NULL ? nl + 1 : text + n;
    }

    char* json = malloc(2 * RANDO_STORE_TAIL + 64);
    if (json == NULL) {
        free(text);
        return -1;
    }
    size_t j = (size_t)sprintf(json, "{\"version\":1,\"lines\":\"");
    j += json_text(json + j, from);
    j += (size_t)sprintf(json + j, "\"}");
    free(text);

    const int result = write_store(store_path, json, j);
    free(json);
    return result;
}

void rando_note_received(
    const char* file, const char* store_name, const char* code, const char* where, const char* what
) {
    char dir[1024], path[1300], store[1300];

    // No data folder: the line is lost, nothing more.
    if (rando_data_dir(dir, sizeof dir) != 0) {
        return;
    }
    rando_join(path, sizeof path, dir, file);

    char line[400];
    const size_t n = rando_received_line(line, sizeof line, (long long)time(NULL), code, where, what);
    rando_append_file(path, line, n < sizeof line ? n : strlen(line));

    // The page's copy, when the port gave the mod a folder to find the store beside.
    if (rando_store_dir(dir, sizeof dir) == 0) {
        rando_join(store, sizeof store, dir, store_name);
        rando_write_received_store(path, store);
    }
}

/* Copies text into out with its tabs and line ends made spaces, so it is one field of a line. */
static size_t one_field(char* out, size_t size, const char* text) {
    size_t n = 0;

    for (; text[n] != 0 && n + 1 < size; ++n) {
        const char c = text[n];
        out[n] = c == '\t' || c == '\n' || c == '\r' ? ' ' : c;
    }

    out[n] = 0;
    return n;
}

size_t rando_received_line(
    char* out,
    size_t size,
    long long when,
    const char* code,
    const char* where,
    const char* what
) {
    char c[64], w[192], r[96];
    one_field(c, sizeof c, code);
    one_field(w, sizeof w, where);
    one_field(r, sizeof r, what);
    const int n = snprintf(out, size, "%lld\t%s\t%s\t%s\n", when, c, w, r);
    return n < 0 ? 0 : (size_t)n;
}
