/* SPDX-License-Identifier: GPL-3.0-or-later
 * The item randomizer's data folder (src/paths.c): the port's folder (data_dir) wins over the one
 * older versions worked out, and a seed remembered in the old folder is carried over once.
 *
 *   paths_test   (run in a scratch folder: it makes folders below the current one)
 */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L /* setenv, unsetenv */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "paths.h"

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c);                                \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

/* An environment variable set, or removed for an empty value. */
static void set_env(const char* k, const char* v) {
#if defined(_WIN32)
    _putenv_s(k, v);
#else
    if (*v != 0) {
        setenv(k, v, 1);
    } else {
        unsetenv(k);
    }
#endif
}

int main(void) {
    char dir[1024], path[1300], text[64];
    static const char port[] = "item-randomizer-paths-test/port/item-randomizer";

    // A seed a run before left in the port's folder is gone.
    remove("item-randomizer-paths-test/port/item-randomizer/seed.txt");

    // The old folder, under a home of the test's own on every system.
    set_env("LOCALAPPDATA", "item-randomizer-paths-test/old");
    set_env("XDG_DATA_HOME", "item-randomizer-paths-test/old");
    set_env("HOME", "item-randomizer-paths-test/old");

    // The port's folder, made as the port makes it (here through the variable, which makes it).
    set_env("OPENRAC_MOD_DATA_DIR", port);
    CHECK(rando_data_dir(dir, sizeof dir) == 0 && strcmp(dir, port) == 0);
    set_env("OPENRAC_MOD_DATA_DIR", "");

    // No port folder: the old one, holding a remembered seed.
    rando_set_port_dir(NULL);
    CHECK(rando_data_dir(dir, sizeof dir) == 0 && strcmp(dir, port) != 0);
    rando_join(path, sizeof path, dir, "seed.txt");
    CHECK(rando_write_file(path, "4ZRJ-6HB7-H6Q5\n", 15) == 0);

    // The port's folder wins, and the seed comes with it.
    rando_set_port_dir(port);
    CHECK(rando_data_dir(dir, sizeof dir) == 0 && strcmp(dir, port) == 0);
    rando_join(path, sizeof path, dir, "seed.txt");
    CHECK(rando_read_file(path, text, sizeof text) == 0 && strcmp(text, "4ZRJ-6HB7-H6Q5") == 0);

    // A seed the new folder has is kept: the old one never overwrites it.
    CHECK(rando_write_file(path, "AAAA-BBBB-CCCC", 14) == 0);
    CHECK(rando_data_dir(dir, sizeof dir) == 0);
    CHECK(rando_read_file(path, text, sizeof text) == 0 && strcmp(text, "AAAA-BBBB-CCCC") == 0);

    // The variable still names the folder outright.
    set_env("OPENRAC_MOD_DATA_DIR", "item-randomizer-paths-test/own");
    CHECK(
        rando_data_dir(dir, sizeof dir) == 0 && strcmp(dir, "item-randomizer-paths-test/own") == 0
    );

    // What was received: a line per reward, added to the end, each field kept on its line.
    char line[512];
    rando_received_line(
        line, sizeof line, 1765400000LL, "4ZRJ-6HB7-H6Q5", "Novalis: the\tplumber", "the Heli-Pack\n"
    );
    CHECK(strcmp(line, "1765400000\t4ZRJ-6HB7-H6Q5\tNovalis: the plumber\tthe Heli-Pack \n") == 0);
    rando_join(path, sizeof path, dir, RANDO_RECEIVED_FILE);
    remove(path);
    CHECK(rando_append_file(path, line, strlen(line)) == 0);
    CHECK(rando_append_file(path, "2\tA\tB\tC\n", 8) == 0);
    char both[512];
    CHECK(rando_read_file(path, both, sizeof both) == 0);
    CHECK(strncmp(both, line, strlen(line)) == 0 && strcmp(both + strlen(line), "2\tA\tB\tC") == 0);
    // The page's store: beside the port's mod-data/<id>, as mod-tools/<id>.
    char store[1300];
    rando_set_port_dir("item-randomizer-paths-test/home/mod-data/item-randomizer");
    set_env("OPENRAC_MOD_TOOLS_DIR", "");
    CHECK(rando_store_dir(store, sizeof store) == 0);
    CHECK(strstr(store, "item-randomizer-paths-test/home") == store);
    CHECK(strstr(store, "mod-tools") != NULL && strstr(store, "mod-data") == NULL);
    rando_set_port_dir(NULL);
    CHECK(rando_store_dir(store, sizeof store) == -1);

    // The stored value: the lines as one JSON string, quotes and backslashes escaped.
    set_env("OPENRAC_MOD_TOOLS_DIR", "item-randomizer-paths-test/tools");
    CHECK(rando_store_dir(store, sizeof store) == 0);
    char spath[1400];
    rando_join(spath, sizeof spath, store, RANDO_RECEIVED_STORE);
    char quoted[] = "3\tA\t\"Q\" \\ B\tC\n";
    CHECK(rando_append_file(path, quoted, strlen(quoted)) == 0);
    CHECK(rando_write_received_store(path, spath) == 0);
    static char json[2048];
    CHECK(rando_read_file(spath, json, sizeof json) == 0);
    CHECK(strncmp(json, "{\"version\":1,\"lines\":\"1765400000\\t4ZRJ-6HB7-H6Q5\\t", 50) == 0);
    CHECK(strstr(json, "\\n2\\tA\\tB\\tC\\n3\\tA\\t\\\"Q\\\" \\\\ B\\tC\\n\"}") != NULL);
    // Written again over the old one.
    CHECK(rando_write_received_store(path, spath) == 0);

    // A history longer than the stored value holds: its last whole lines only.
    remove(path);
    static char many[RANDO_STORE_TAIL + 4096];
    size_t at = 0;
    for (int i = 0; at + 64 < sizeof many; ++i) {
        at += (size_t)snprintf(many + at, sizeof many - at, "%d\tSEED\tsomewhere\tsomething\n", i);
    }
    CHECK(rando_write_file(path, many, at) == 0);
    CHECK(rando_write_received_store(path, spath) == 0);
    FILE* sf = fopen(spath, "rb");
    CHECK(sf != NULL);
    static char big[2 * RANDO_STORE_TAIL + 64];
    const size_t got = fread(big, 1, sizeof big - 1, sf);
    fclose(sf);
    big[got] = 0;
    CHECK(got < (1u << 20));
    // It starts at a whole line (a number), and ends with the last.
    CHECK(big[22] >= '0' && big[22] <= '9' && strstr(big, "\\tsomething\\n\"}") != NULL);
    CHECK(strstr(big, "\"lines\":\"0\\t") == NULL);

    // The spoiler in the store: escaped, and null when the setting is off.
    rando_join(spath, sizeof spath, store, RANDO_SPOILER_STORE_RAC1);
    CHECK(rando_write_spoiler_store(spath, "U:4ZRJ-6HB7-H6Q5", "Novalis\n  \"A\" \\ B\tC\n") == 0);
    CHECK(rando_read_file(spath, json, sizeof json) == 0);
    CHECK(strcmp(json,
                 "{\"version\":1,\"seed\":\"U:4ZRJ-6HB7-H6Q5\","
                 "\"text\":\"Novalis\\n  \\\"A\\\" \\\\ B\\tC\\n\"}")
          == 0);
    CHECK(rando_write_spoiler_store(spath, "4ZRJ-6HB7-H6Q5", NULL) == 0);
    CHECK(rando_read_file(spath, json, sizeof json) == 0);
    CHECK(strcmp(json, "{\"version\":1,\"seed\":\"4ZRJ-6HB7-H6Q5\",\"text\":null}") == 0);

    // A reward noted (Going Commando's): its line in that game's own file, the file's end in its store.
    CHECK(rando_data_dir(dir, sizeof dir) == 0);
    rando_join(path, sizeof path, dir, RANDO_RECEIVED_FILE_RAC2);
    remove(path);
    rando_note_received(RANDO_RECEIVED_FILE_RAC2, RANDO_RECEIVED_STORE_RAC2, "C7Z:CRR5-SERE-X199",
                        "Oozla: Megacorp scientist", "Tractor Beam");
    CHECK(rando_read_file(path, json, sizeof json) == 0
          && strstr(json, "\tC7Z:CRR5-SERE-X199\tOozla: Megacorp scientist\tTractor Beam") != NULL);
    rando_join(spath, sizeof spath, store, RANDO_RECEIVED_STORE_RAC2);
    CHECK(rando_read_file(spath, json, sizeof json) == 0
          && strncmp(json, "{\"version\":1,\"lines\":\"", 22) == 0
          && strstr(json, "\\tOozla: Megacorp scientist\\tTractor Beam\\n\"}") != NULL);

    // A line too long for out is cut, and says what it needed.
    CHECK(rando_received_line(line, 8, 1, "A", "B", "C") == 8 && strlen(line) == 7);

    puts("paths: ok");
    return 0;
}
