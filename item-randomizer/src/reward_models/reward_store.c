/* SPDX-License-Identifier: MIT */
#ifndef _WIN32
#define _GNU_SOURCE /* dladdr */
#endif
#include "reward_store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <dirent.h>
#include <dlfcn.h>
#include <sys/stat.h>
#endif

#define RS_PATH 1024
#define RS_FILE_MAX (64u << 20)

#ifdef _WIN32
static wchar_t* rs_wide(const char* path) {
    int n = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    wchar_t* w = n > 0 ? malloc((size_t)n * sizeof *w) : NULL;

    if (w && MultiByteToWideChar(CP_UTF8, 0, path, -1, w, n) != n) {
        free(w);
        w = NULL;
    }

    return w;
}
#endif

static FILE* rs_open(const char* path, const char* mode) {
#ifdef _WIN32
    wchar_t wmode[4] = {0};
    wchar_t* w = rs_wide(path);
    FILE* f;
    size_t i;

    for (i = 0; i < 3 && mode[i]; ++i) {
        wmode[i] = (wchar_t)mode[i];
    }

    f = w ? _wfopen(w, wmode) : NULL;
    free(w);
    return f;
#else
    return fopen(path, mode);
#endif
}

static void rs_remove(const char* path) {
#ifdef _WIN32
    wchar_t* w = rs_wide(path);

    if (w) {
        _wremove(w);
    }

    free(w);
#else
    remove(path);
#endif
}

static void rs_mkdir(const char* path) {
#ifdef _WIN32
    wchar_t* w = rs_wide(path);

    if (w) {
        _wmkdir(w);
    }

    free(w);
#else
    mkdir(path, 0777);
#endif
}

/* Makes every folder above the file `path`. */
static void rs_parents(const char* path) {
    char dir[RS_PATH];
    size_t i;

    if (strlen(path) >= sizeof dir) {
        return;
    }

    strcpy(dir, path);

    for (i = 1; dir[i]; ++i) {
        if ((dir[i] == '/' || dir[i] == '\\') && dir[i - 1] != ':') {
            char c = dir[i];
            dir[i] = 0;
            rs_mkdir(dir);
            dir[i] = c;
        }
    }
}

static int rs_join(char* out, const char* dir, const char* name) {
    int n = snprintf(out, RS_PATH, "%s/%s", dir, name);
    return n > 0 && n < RS_PATH ? 0 : -1;
}

static unsigned char* rs_read(const char* path, size_t* size) {
    FILE* f = rs_open(path, "rb");
    unsigned char* data = NULL;
    long n;

    if (!f) {
        return NULL;
    }

    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) >= 0 && (unsigned long)n <= RS_FILE_MAX
        && fseek(f, 0, SEEK_SET) == 0 && (data = malloc((size_t)n + 1)) != NULL) {
        if (fread(data, 1, (size_t)n, f) == (size_t)n) {
            data[n] = 0;
            *size = (size_t)n;
        } else {
            free(data);
            data = NULL;
        }
    }

    fclose(f);
    return data;
}

static int rs_write(const char* path, const unsigned char* data, size_t size) {
    FILE* f;
    int ok;

    rs_parents(path);
    f = rs_open(path, "wb");

    if (!f) {
        return -1;
    }

    ok = fwrite(data, 1, size, f) == size;
    return fclose(f) == 0 && ok ? 0 : -1;
}

static int rs_copy(const char* from, const char* to, const char* name) {
    char a[RS_PATH], b[RS_PATH];
    unsigned char* data;
    size_t size = 0;
    int result;

    if (rs_join(a, from, name) || rs_join(b, to, name) || !(data = rs_read(a, &size))) {
        return -1;
    }

    result = rs_write(b, data, size);
    free(data);
    return result;
}

/* Whether `name` of `a` and of `b` are there and the same; -1 if `a`'s is not there. */
static int rs_same(const char* a, const char* b, const char* name) {
    char pa[RS_PATH], pb[RS_PATH];
    unsigned char *da, *db;
    size_t na = 0, nb = 0;
    int same;

    if (rs_join(pa, a, name) || !(da = rs_read(pa, &na))) {
        return -1;
    }

    db = rs_join(pb, b, name) ? NULL : rs_read(pb, &nb);
    same = db && na == nb && memcmp(da, db, na) == 0;
    free(da);
    free(db);
    return same;
}

/* A files.txt line: a relative path inside the set, '/'-separated, without "..". */
static int rs_entry_ok(const char* s) {
    const char* p = s;

    if (!*s || *s == '/' || strchr(s, '\\') || strchr(s, ':') || !strcmp(s, "generated.json")
        || !strcmp(s, "files.txt")) {
        return 0;
    }

    while (*p) {
        const char* end = strchr(p, '/');
        size_t n = end ? (size_t)(end - p) : strlen(p);

        if (n == 0 || (n == 2 && p[0] == '.' && p[1] == '.') || (n == 1 && p[0] == '.')) {
            return 0;
        }

        p += n + (end ? 1 : 0);
    }

    return 1;
}

/* A growing text of '\n'-ended lines. */
typedef struct {
    char* text;
    size_t size, cap;
    int failed;
} RSList;

static void rs_add(RSList* list, const char* line) {
    size_t n = strlen(line);

    if (list->failed) {
        return;
    }

    if (list->size + n + 2 > list->cap) {
        size_t cap = list->cap ? list->cap * 2 : 4096;
        char* text;

        while (cap < list->size + n + 2) {
            cap *= 2;
        }

        if (!(text = realloc(list->text, cap))) {
            list->failed = 1;
            return;
        }

        list->text = text;
        list->cap = cap;
    }

    memcpy(list->text + list->size, line, n);
    list->size += n;
    list->text[list->size++] = '\n';
    list->text[list->size] = 0;
}

/* Adds every file under `dir` (`rel` inside the set), except the set's own two markers. */
static void rs_walk(const char* set, const char* rel, RSList* list, int depth) {
    char dir[RS_PATH];

    if (depth > 8 || (*rel ? rs_join(dir, set, rel) : snprintf(dir, sizeof dir, "%s", set) < 0)) {
        list->failed = 1;
        return;
    }

#ifdef _WIN32
    {
        char pattern[RS_PATH];
        wchar_t* w;
        WIN32_FIND_DATAW found;
        HANDLE h;

        if (rs_join(pattern, dir, "*") || !(w = rs_wide(pattern))) {
            list->failed = 1;
            return;
        }

        h = FindFirstFileW(w, &found);
        free(w);

        if (h == INVALID_HANDLE_VALUE) {
            return;
        }

        do {
            char name[RS_PATH], sub[RS_PATH];

            if (!wcscmp(found.cFileName, L".") || !wcscmp(found.cFileName, L"..")) {
                continue;
            }

            if (WideCharToMultiByte(CP_UTF8, 0, found.cFileName, -1, name, sizeof name, NULL, NULL)
                    <= 0
                || (*rel ? rs_join(sub, rel, name) : snprintf(sub, sizeof sub, "%s", name) < 0)) {
                list->failed = 1;
                break;
            }

            if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                rs_walk(set, sub, list, depth + 1);
            } else if (rs_entry_ok(sub)) {
                rs_add(list, sub);
            }
        } while (!list->failed && FindNextFileW(h, &found));

        FindClose(h);
    }
#else
    {
        DIR* d = opendir(dir);
        struct dirent* e;

        if (!d) {
            return;
        }

        while (!list->failed && (e = readdir(d)) != NULL) {
            char sub[RS_PATH], full[RS_PATH];
            struct stat st;

            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) {
                continue;
            }

            if ((*rel ? rs_join(sub, rel, e->d_name)
                      : snprintf(sub, sizeof sub, "%s", e->d_name) < 0)
                || rs_join(full, set, sub) || stat(full, &st)) {
                list->failed = 1;
                break;
            }

            if (S_ISDIR(st.st_mode)) {
                rs_walk(set, sub, list, depth + 1);
            } else if (rs_entry_ok(sub)) {
                rs_add(list, sub);
            }
        }

        closedir(d);
    }
#endif
}

static int rs_line_order(const void* a, const void* b) {
    return strcmp(*(char* const*)a, *(char* const*)b);
}

/* The set's files, one per '\n'-ended line, sorted: those its files.txt lists, or, for a set made
 * before the generator wrote one, those in its folder. NULL if it cannot be read or a line is not a
 * path inside the set. */
static char* rs_list(const char* set) {
    char path[RS_PATH], **lines = NULL, *line, *next;
    unsigned char* raw;
    size_t size = 0, count = 0, i;
    RSList list = {0};
    RSList sorted = {0};

    if (rs_join(path, set, "files.txt")) {
        return NULL;
    }

    if ((raw = rs_read(path, &size)) != NULL) {
        for (line = (char*)raw; line && *line; line = next) {
            size_t n;
            next = strchr(line, '\n');

            if (next) {
                *next++ = 0;
            }

            n = strlen(line);

            if (n && line[n - 1] == '\r') {
                line[n - 1] = 0;
            }

            if (!*line) {
                continue;
            }

            if (!rs_entry_ok(line)) {
                list.failed = 1;
                break;
            }

            rs_add(&list, line);
        }

        free(raw);
    } else {
        rs_walk(set, "", &list, 0);
    }

    if (list.failed) {
        free(list.text);
        return NULL;
    }

    for (i = 0; i < list.size; ++i) {
        count += list.text[i] == '\n';
    }

    if (count && !(lines = malloc(count * sizeof *lines))) {
        free(list.text);
        return NULL;
    }

    for (i = 0, line = list.text; line && *line; line = next) {
        next = strchr(line, '\n');
        *next++ = 0;
        lines[i++] = line;
    }

    qsort(lines, count, sizeof *lines, rs_line_order);
    rs_add(&sorted, "");
    sorted.size = 0;

    if (sorted.text) {
        sorted.text[0] = 0;
    }

    for (i = 0; i < count; ++i) {
        rs_add(&sorted, lines[i]);
    }

    free(lines);
    free(list.text);

    if (sorted.failed) {
        free(sorted.text);
        return NULL;
    }

    return sorted.text;
}

/* A set is complete when its generated.json is there: the generator writes it last, and so does
 * this. */
static int rs_complete(const char* set) {
    char path[RS_PATH];
    FILE* f;

    if (!set || rs_join(path, set, "generated.json") || !(f = rs_open(path, "rb"))) {
        return 0;
    }

    fclose(f);
    return 1;
}

static int rs_copy_set(const char* from, const char* to) {
    char path[RS_PATH], *list, *line, *next;
    int result = 0;

    if (!(list = rs_list(from))) {
        return -1;
    }

    if (rs_join(path, to, "generated.json") == 0) {
        rs_remove(path);
    }

    for (line = list; *line; line = next) {
        next = strchr(line, '\n');
        *next = 0;

        if (rs_copy(from, to, line)) {
            result = -1;
            break;
        }

        *next++ = '\n';
    }

    if (result == 0
        && (rs_join(path, to, "files.txt") || rs_write(path, (unsigned char*)list, strlen(list))
            || rs_copy(from, to, "generated.json"))) {
        result = -1;
    }

    free(list);
    return result;
}

/* Whether the two complete sets are the same generation, listing the same files. */
static int rs_same_set(const char* a, const char* b) {
    char *la, *lb;
    int same;

    if (!rs_complete(b) || rs_same(a, b, "generated.json") != 1) {
        return 0;
    }

    la = rs_list(a);
    lb = rs_list(b);
    same = la && lb && !strcmp(la, lb);
    free(la);
    free(lb);
    return same;
}

int rs_sync(const char* models, const char* store, const char* previous) {
    if (!models || !store) {
        return RS_NOTHING;
    }

    if (rs_complete(models)) {
        if (rs_same_set(models, store)) {
            return RS_NOTHING;
        }

        return rs_copy_set(models, store) ? -1 : RS_SAVED;
    }

    if (rs_complete(store)) {
        return rs_copy_set(store, models) ? -1 : RS_RESTORED;
    }

    if (rs_complete(previous)) {
        return rs_copy_set(previous, models) || rs_copy_set(models, store) ? -1 : RS_RESTORED;
    }

    return RS_NOTHING;
}

int rs_mod_dir(char* out, size_t size) {
    char path[RS_PATH];
    int level;

#ifdef _WIN32
    static wchar_t wide[RS_PATH];
    HMODULE self = NULL;
    DWORD n;

    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            (LPCWSTR)(void*)&rs_mod_dir, &self
        )
        || (n = GetModuleFileNameW(self, wide, RS_PATH)) == 0 || n >= RS_PATH
        || WideCharToMultiByte(CP_UTF8, 0, wide, -1, path, sizeof path, NULL, NULL) <= 0) {
        return -1;
    }
#else
    Dl_info info;

    if (!dladdr((void*)&rs_mod_dir, &info) || !info.dli_fname
        || strlen(info.dli_fname) >= sizeof path) {
        return -1;
    }

    strcpy(path, info.dli_fname);
#endif

    /* The library is in a folder of the mod's (lib/<platform>/): go up to the manifest. */
    for (level = 0; level < 4; ++level) {
        char manifest[RS_PATH];
        char* cut = strrchr(path, '/');
        char* back = strrchr(path, '\\');
        FILE* f;

        if (back && (!cut || back > cut)) {
            cut = back;
        }

        if (!cut) {
            return -1;
        }

        *cut = 0;

        if (rs_join(manifest, path, "openrac-mod.json") == 0 && (f = rs_open(manifest, "rb"))) {
            fclose(f);

            if (strlen(path) >= size) {
                return -1;
            }

            strcpy(out, path);
            return 0;
        }
    }

    return -1;
}

int rs_previous_dir(const char* mod, char* out, size_t size) {
    const char* slash = strrchr(mod, '/');
    const char* back = strrchr(mod, '\\');
    int n;

    if (back && (!slash || back > slash)) {
        slash = back;
    }

    if (!slash || !slash[1]) {
        return -1;
    }

    n = snprintf(out, size, "%.*s/.previous/%s", (int)(slash - mod), mod, slash + 1);
    return n > 0 && (size_t)n < size ? 0 : -1;
}
