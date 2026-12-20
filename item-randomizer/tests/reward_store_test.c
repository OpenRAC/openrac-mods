/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/reward_models/reward_store.h"
#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define make_dir(p) mkdir(p, 0777)
#endif

static char root[512], models[600], store[600], previous[600];

static void put(const char* dir, const char* name, const char* text) {
    char path[800];
    FILE* f;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    f = fopen(path, "wb");
    assert(f);
    fputs(text, f);
    fclose(f);
}

/* The file's text, or "" when it is not there. */
static const char* get(const char* dir, const char* name) {
    static char text[256];
    char path[800];
    size_t n;
    FILE* f;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    text[0] = 0;

    if ((f = fopen(path, "rb")) != NULL) {
        n = fread(text, 1, sizeof text - 1, f);
        text[n] = 0;
        fclose(f);
    }

    return text;
}

static void drop(const char* dir, const char* name) {
    char path[800];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    remove(path);
}

/* A generated set in the mod's folder, as the generator leaves it. */
static void generate(const char* id, const char* mesh) {
    char sub[700];
    make_dir(models);
    snprintf(sub, sizeof sub, "%s/game-assets", models);
    make_dir(sub);
    snprintf(sub, sizeof sub, "%s/game-assets/level_00", models);
    make_dir(sub);
    put(models, "ship.glb", mesh);
    put(models, "game-assets/level_00/moby_0020.png", "texture");
    put(models, "files.txt", "game-assets/level_00/moby_0020.png\r\nship.glb\n");
    put(models, "generated.json", id);
}

/* What an update of the mod does: its folder comes back without the generated set. */
static void update(void) {
    drop(models, "ship.glb");
    drop(models, "game-assets/level_00/moby_0020.png");
    drop(models, "files.txt");
    drop(models, "generated.json");
}

int main(int argc, char** argv) {
    char mod[512];
    assert(argc == 2);
    snprintf(root, sizeof root, "%s", argv[1]);
    make_dir(root);
    snprintf(models, sizeof models, "%s/reward-models", root);
    snprintf(store, sizeof store, "%s/data-reward-models", root);
    snprintf(previous, sizeof previous, "%s/previous-reward-models", root);
    update();
    drop(store, "ship.glb");
    drop(store, "game-assets/level_00/moby_0020.png");
    drop(store, "files.txt");
    drop(store, "generated.json");
    drop(previous, "generated.json");

    /* Nothing generated yet: nothing to keep or bring back. */
    assert(rs_sync(models, store, NULL) == RS_NOTHING);

    /* Generated: kept in the data folder, once. */
    generate("{\"id\":\"1\"}", "mesh one");
    assert(rs_sync(models, store, NULL) == RS_SAVED);
    assert(!strcmp(get(store, "ship.glb"), "mesh one"));
    assert(!strcmp(get(store, "game-assets/level_00/moby_0020.png"), "texture"));
    assert(!strcmp(get(store, "generated.json"), "{\"id\":\"1\"}"));
    assert(rs_sync(models, store, NULL) == RS_NOTHING);

    /* An update took the set away: it comes back from the data folder. */
    update();
    assert(rs_sync(models, store, NULL) == RS_RESTORED);
    assert(!strcmp(get(models, "ship.glb"), "mesh one"));
    assert(!strcmp(get(models, "game-assets/level_00/moby_0020.png"), "texture"));
    assert(!strcmp(get(models, "generated.json"), "{\"id\":\"1\"}"));
    assert(rs_sync(models, store, NULL) == RS_NOTHING);

    /* Generated again (a newer generator): the new set replaces the kept one. */
    generate("{\"id\":\"2\"}", "mesh two");
    assert(rs_sync(models, store, NULL) == RS_SAVED);
    assert(!strcmp(get(store, "ship.glb"), "mesh two"));
    assert(!strcmp(get(store, "generated.json"), "{\"id\":\"2\"}"));

    /* A set the generator did not finish (no generated.json) is neither kept nor overwritten. */
    drop(models, "generated.json");
    put(models, "ship.glb", "half");
    assert(rs_sync(models, store, NULL) == RS_RESTORED);
    assert(!strcmp(get(models, "ship.glb"), "mesh two"));

    /* A list that names a file outside the set copies nothing: the kept set stays as it was. */
    put(models, "files.txt", "../outside.glb\n");
    put(models, "generated.json", "{\"id\":\"3\"}");
    assert(rs_sync(models, store, NULL) == -1);
    assert(!strcmp(get(store, "generated.json"), "{\"id\":\"2\"}"));
    assert(!strcmp(get(store, "ship.glb"), "mesh two"));
    assert(rs_sync("", NULL, NULL) == RS_NOTHING);

    /* A set from before the generator listed its files: its folder's files are kept. */
    update();
    drop(store, "generated.json");
    drop(store, "ship.glb");
    drop(store, "files.txt");
    generate("{\"format\": 1}", "old mesh");
    drop(models, "files.txt");
    assert(rs_sync(models, store, NULL) == RS_SAVED);
    assert(!strcmp(get(store, "ship.glb"), "old mesh"));
    assert(!strcmp(get(store, "game-assets/level_00/moby_0020.png"), "texture"));
    assert(!strcmp(get(store, "files.txt"), "game-assets/level_00/moby_0020.png\nship.glb\n"));
    assert(rs_sync(models, store, NULL) == RS_NOTHING);

    /* Nothing kept yet, and an update took the set: the launcher's copy of the mod's folder from
     * before the update brings it back, and it is kept from then on. */
    {
        char sub[700];
        make_dir(previous);
        snprintf(sub, sizeof sub, "%s/game-assets", previous);
        make_dir(sub);
        snprintf(sub, sizeof sub, "%s/game-assets/level_00", previous);
        make_dir(sub);
        put(previous, "ship.glb", "previous mesh");
        put(previous, "game-assets/level_00/moby_0020.png", "texture");
        put(previous, "generated.json", "{\"format\": 1}");
    }
    update();
    drop(store, "generated.json");
    assert(rs_sync(models, store, previous) == RS_RESTORED);
    assert(!strcmp(get(models, "ship.glb"), "previous mesh"));
    assert(!strcmp(get(models, "game-assets/level_00/moby_0020.png"), "texture"));
    assert(!strcmp(get(store, "ship.glb"), "previous mesh"));
    assert(rs_sync(models, store, previous) == RS_NOTHING);
    {
        char dir[600];
        assert(rs_previous_dir("C:/x/plugins/item-randomizer", dir, sizeof dir) == 0);
        assert(!strcmp(dir, "C:/x/plugins/.previous/item-randomizer"));
        assert(rs_previous_dir("C:\\x\\plugins\\mod", dir, sizeof dir) == 0);
        assert(!strcmp(dir, "C:\\x\\plugins/.previous/mod"));
        assert(rs_previous_dir("mod", dir, sizeof dir) == -1);
        assert(rs_previous_dir("C:/x/mod", dir, 4) == -1);
    }

    /* The folder found holds a manifest (this program is in none of a mod's, but a folder above it
     * may hold one), and a path that does not fit is refused. */
    if (rs_mod_dir(mod, sizeof mod) == 0) {
        char manifest[600];
        FILE* f;
        snprintf(manifest, sizeof manifest, "%s/openrac-mod.json", mod);
        assert((f = fopen(manifest, "rb")) != NULL);
        fclose(f);
    }

    assert(rs_mod_dir(mod, 1) == -1);
    puts("reward store ok");
    return 0;
}
