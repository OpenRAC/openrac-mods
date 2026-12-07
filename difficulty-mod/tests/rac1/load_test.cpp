// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The difficulty mod's library as the port loads it in Ratchet & Clank, against a host table and
// game memory made here (openrac_mod.h): it reports its id, refuses a game it is not for, an
// unknown disc and an OpenRAC without its hook points, takes them with their signatures on both discs; with the sliders at
// 1.0 each hook calls the game's function exactly as it was called; with them moved, each scales
// what it should (hits, damage once a hit, rounds, bolts, speed, prices without compounding); and
// on a level laid out here, the enemy count copies enemies only within the pool's budget, leaves
// the scripted ones alone and keeps the slots the game needs free.
//
// Run with the library's path: difficulty_rac1_load_test <difficulty.dylib|.so|.dll>.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "classes.h"
#include "discs.h"
#include "openrac/openrac_mod.h"
#include "rules.h"

#if defined(_WIN32)
#include <windows.h>

static void* open_library(const char* path) {
    return (void*)LoadLibraryA(path);
}

static void* symbol(void* lib, const char* name) {
    return (void*)GetProcAddress((HMODULE)lib, name);
}
#else
#include <dlfcn.h>

static void* open_library(const char* path) {
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}

static void* symbol(void* lib, const char* name) {
    return dlsym(lib, name);
}
#endif

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (0)

using namespace difficulty::rac1;

namespace {

constexpr std::uint32_t kMemory = 0x00800000u;
std::uint8_t* g_mem;
std::string g_failed;
int g_level = 3;
const char* g_disc = "pal";
std::map<std::string, double> g_floats;
std::map<std::string, std::string> g_strings;
std::map<std::string, int> g_bools;
std::string g_refuse_hook;  // a hook point this host lacks

const Disc& disc() {
    return std::strcmp(g_disc, "pal") == 0 ? kDiscs[0] : kDiscs[1];
}

template <class T>
T get(std::uint32_t at) {
    T v;
    std::memcpy(&v, g_mem + at, sizeof v);
    return v;
}

template <class T>
void put(std::uint32_t at, T v) {
    std::memcpy(g_mem + at, &v, sizeof v);
}

// ---- The game's side: the hook points' originals, recording their calls ----

std::vector<int> g_damage_calls;

void game_take_damage(std::int32_t n) {
    g_damage_calls.push_back(n);
}

std::uint32_t g_hit_returned;

std::uint32_t game_get_hit(std::uint32_t, std::int32_t, std::int32_t) {
    return g_hit_returned;
}

std::vector<std::pair<int, int>> g_ammo_calls;

std::int32_t game_take_ammo(std::int32_t item, std::int32_t amount) {
    g_ammo_calls.push_back({item, amount});
    return 1;
}

int g_bolts_seen[2];

void game_record_death(std::uint32_t m, std::int32_t, std::int32_t) {
    g_bolts_seen[0] = get<std::int16_t>(m + 0xB4u);
    g_bolts_seen[1] = get<std::int16_t>(m + 0xB6u);
}

int g_loads;

std::uint32_t game_load_gameplay(std::int32_t) {
    ++g_loads;
    return 0x00123450u;
}

float g_approach_seen[3];

void game_approach_speed(float up, float down) {
    g_approach_seen[0] = up;
    g_approach_seen[1] = down;
    g_approach_seen[2] = get<float>(disc().hero + 0x190u);
}

float g_tick_seen;
// The moby loop's steps as the mod runs them: U an update, A an animation step, R a bounds'
// refresh.
std::string g_loop;

// Each update adds one draw callback, as an enemy's beam or glow does (AddDrawCallback).
void game_update(std::uint32_t moby) {
    g_tick_seen = get<float>(disc().tick + 12u);
    g_loop += 'U';
    const std::int32_t n = get<std::int32_t>(disc().draw_count);
    put<std::uint32_t>(disc().draw_funcs + 4u * n, 0xD0u);
    put<std::uint32_t>(disc().draw_args + 4u * n, moby);
    put<std::int32_t>(disc().draw_count, n + 1);
}

// The frame's draw callbacks: how many, and whether each is the update's for moby.
int draws_of(std::uint32_t moby) {
    const std::int32_t n = get<std::int32_t>(disc().draw_count);
    for (std::int32_t i = 0; i < n; ++i) {
        if (get<std::uint32_t>(disc().draw_funcs + 4u * i) != 0xD0u
            || get<std::uint32_t>(disc().draw_args + 4u * i) != moby) {
            return -1;
        }
    }
    return n;
}

void game_step_anim(std::uint32_t) {
    g_loop += 'A';
}

void game_refresh(std::uint32_t) {
    g_loop += 'R';
}

void game_ball(std::uint32_t) {
    put<std::int32_t>(disc().hero + 0x22A8u, get<std::int32_t>(disc().hero + 0x22A8u) + 1);
}

// The game's functions the mod calls: a CreateMoby and DeleteMoby over the pool laid out below, a
// floor everywhere at 0.5 and no walls.
int g_created, g_deleted, g_built;

std::uint32_t pool_word(int i) {
    return get<std::uint32_t>(disc().pool + 4u * static_cast<std::uint32_t>(i));
}

std::uint32_t game_create(std::int32_t cls) {
    const std::uint32_t spare = pool_word(1), end = pool_word(2),
                        pvars = get<std::uint32_t>(disc().pool + 0x10u);

    for (std::uint32_t m = spare; m < end; m += 0x100u) {
        if (g_mem[m + 0x20] >= 0xFE) {
            if (g_mem[m + 0x20] == 0xFF) {
                g_mem[m + 0x120] = 0xFF;
            }

            std::memset(g_mem + m, 0, 0x100);
            put<std::int16_t>(m + 0xA6u, static_cast<std::int16_t>(cls));
            g_mem[m + 0x21] = 0xFF;
            g_mem[m + 0xA4] = 0xFF;
            put<std::uint32_t>(m + 0x78u, pvars + (m - spare) / 2u);
            ++g_created;
            return m;
        }
    }

    return 0;
}

void game_delete(std::uint32_t m) {
    g_mem[m + 0x20] = m < pool_word(1) ? 0xFD : 0xFE;
    ++g_deleted;
}

void game_build(std::uint32_t) {
    ++g_built;
}

float game_ground(std::uint32_t, std::int32_t, float) {
    return 0.5f;
}

std::int32_t game_line(std::uint32_t, std::uint32_t, std::int32_t, std::uint32_t, std::uint32_t) {
    return 0;
}

// ---- The host table ----

struct Taken {
    std::string name, signature;
    void* replacement;
};

std::vector<Taken> g_hooks;

void host_log(openrac_mod*, int level, const char* text) {
    std::printf("[%d] difficulty: %s\n", level, text);
}

void host_fail(openrac_mod*, const char* reason) {
    g_failed = reason;
}

int setting_bool(openrac_mod*, const char* key) {
    return g_bools.count(key) ? g_bools[key] : 0;
}

std::int64_t setting_int(openrac_mod*, const char* key) {
    return std::strcmp(key, "chaos_minutes") == 0 ? 3 : 0;
}

double setting_float(openrac_mod*, const char* key) {
    return g_floats.count(key) ? g_floats[key] : 1.0;
}

const char* setting_string(openrac_mod*, const char* key) {
    static std::string out;
    out = g_strings.count(key) ? g_strings[key] : "";
    return out.c_str();
}

void* original_for(const std::string& name) {
    if (name == "rac1.player.take_damage") {
        return (void*)game_take_damage;
    }

    if (name == "rac1.combat.get_hit") {
        return (void*)game_get_hit;
    }

    if (name == "rac1.weapon.take_ammo") {
        return (void*)game_take_ammo;
    }

    if (name == "rac1.moby.record_death") {
        return (void*)game_record_death;
    }

    if (name == "rac1.level.load_gameplay") {
        return (void*)game_load_gameplay;
    }

    if (name == "rac1.player.approach_speed") {
        return (void*)game_approach_speed;
    }

    if (name == "rac1.moby.nanotech_ball.update") {
        return (void*)game_ball;
    }

    return (void*)game_update;
}

int host_hook(
    openrac_mod*, const char* name, const char* signature, void* replacement, void** original
) {
    if (g_refuse_hook == name) {
        return OPENRAC_HOOK_UNKNOWN;
    }

    g_hooks.push_back({name, signature, replacement});
    *original = original_for(name);
    return OPENRAC_HOOK_OK;
}

openrac_frame_fn g_frame;
void* g_frame_user;

int host_on_frame(openrac_mod*, openrac_frame_fn fn, void* user) {
    g_frame = fn;
    g_frame_user = user;
    return 0;
}

int host_on_pad(openrac_mod*, openrac_pad_fn, void*) {
    return 0;
}

void* host_function(const char* name) {
    const Disc& d = disc();

    if (std::strcmp(name, d.create_moby) == 0) {
        return (void*)game_create;
    }

    if (std::strcmp(name, d.delete_moby) == 0) {
        return (void*)game_delete;
    }

    if (std::strcmp(name, d.build_matrix) == 0) {
        return (void*)game_build;
    }

    if (std::strcmp(name, d.ground) == 0) {
        return (void*)game_ground;
    }

    if (std::strcmp(name, d.step_anim) == 0) {
        return (void*)game_step_anim;
    }

    if (std::strcmp(name, d.refresh_bounds) == 0) {
        return (void*)game_refresh;
    }

    if (std::strcmp(name, d.line) == 0) {
        return (void*)game_line;
    }

    return nullptr;
}

void* host_function_at(openrac_gaddr) {
    return nullptr;
}

openrac_gaddr identity(openrac_gaddr a) {
    return a;
}

openrac_gaddr identity_level(int, openrac_gaddr a) {
    return a;
}

int loaded_level() {
    return g_level;
}

openrac_gaddr g_sp = 0x007F0000u;

openrac_gaddr stack_push(std::uint32_t size, openrac_gaddr* saved) {
    *saved = g_sp;
    g_sp -= (size + 15u) & ~15u;
    return g_sp;
}

void stack_pop(openrac_gaddr saved) {
    g_sp = saved;
}

// The port's side of the party's rules: what the mod published, and its listener.
std::vector<std::uint8_t> g_published;
std::string g_published_text;
int g_publishes;
openrac_party_rules_fn g_rules_fn;
void* g_rules_user = nullptr;

int host_mod_count() {
    return 0;
}

int host_mod_entry(int, openrac_mod_entry*) {
    return OPENRAC_HOOK_UNKNOWN;
}

int host_mod_setting(int, int, openrac_mod_setting*) {
    return OPENRAC_HOOK_UNKNOWN;
}

int host_rules_publish(openrac_mod*, const void* data, std::uint32_t size, const char* text) {
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    g_published.assign(bytes, bytes + size);
    g_published_text = text;
    ++g_publishes;
    return OPENRAC_HOOK_OK;
}

int host_rules_read(int, void*, std::uint32_t, std::uint32_t*) {
    return -1;
}

const char* host_rules_text(int) {
    return "";
}

int host_on_rules(openrac_mod*, openrac_party_rules_fn fn, void* user) {
    g_rules_fn = fn;
    g_rules_user = user;
    return 0;
}

int host_rules_deliver(int, const void*, std::uint32_t) {
    return OPENRAC_HOOK_UNKNOWN;
}

void host_replay(int) {}

int host_replaying() {
    return 0;
}

// The port's play status (needed for play_notice) and the events' card shown last.
int host_play_status(openrac_play_status*) {
    return OPENRAC_HOOK_OK;
}

std::string g_notice;
std::vector<std::string> g_notices;  // each card shown, "" for one taken away

int host_notice(openrac_mod*, const char* text) {
    g_notice = text ? text : "";
    g_notices.push_back(g_notice);
    return OPENRAC_HOOK_OK;
}

// What the card or line for an event says: the event's name on a port with cards (SDK 1.43), else
// "Chaos: " and its whole text; -1 for "back to normal".
std::string shown(int event) {
#if defined(OPENRAC_CARD_BOLT)
    if (event < 0) {
        return "Chaos: Back to normal";
    }
    const std::string name = difficulty::kEvents[event].name;
    return "Chaos: " + name.substr(0, name.find(": "));
#else
    return event < 0 ? "Chaos: back to normal" : std::string("Chaos: ") + difficulty::kEvents[event].name;
#endif
}

#if defined(OPENRAC_CARD_BOLT)
// A card (SDK 1.43): its title as the line, a change of title only; its bar as sent last.
float g_card_bar = -1.0f;

int host_card(openrac_mod*, const char* key, const openrac_card* card) {
    const std::string title = card != nullptr && card->title != nullptr ? card->title : "";
    if (key == nullptr || std::string(key) != "event"
        || (card != nullptr && card->icon != OPENRAC_CARD_BOLT)) {
        return OPENRAC_E_UNKNOWN;
    }
    g_card_bar = card != nullptr ? card->progress : -1.0f;
    if (title != g_notice) {
        g_notice = title;
        g_notices.push_back(title);
    }
    return OPENRAC_OK;
}
#endif

openrac_api make_api(const char* game, const char* version) {
    openrac_api api;
    std::memset(&api, 0, sizeof api);
    api.size = sizeof api;
    api.api_major = OPENRAC_MOD_API_MAJOR;
    api.api_minor = OPENRAC_MOD_API_MINOR;
    api.game = game;
    api.version = version;
    api.openrac_version = "test";
    api.platform = "test";
    api.memory = g_mem;
    api.log = host_log;
    api.fail = host_fail;
    api.setting_bool = setting_bool;
    api.setting_int = setting_int;
    api.setting_float = setting_float;
    api.setting_string = setting_string;
    api.hook = host_hook;
    api.on_frame = host_on_frame;
    api.play_status = host_play_status;
    api.play_notice = host_notice;
#if defined(OPENRAC_CARD_BOLT)
    api.play_card = host_card;
#endif
    api.on_pad = host_on_pad;
    api.function = host_function;
    api.function_at = host_function_at;
    api.relocate_data = identity;
    api.relocate_level_data = identity_level;
    api.loaded_level = loaded_level;
    api.stack_push = stack_push;
    api.stack_pop = stack_pop;
    api.mod_count = host_mod_count;
    api.mod_entry = host_mod_entry;
    api.mod_setting = host_mod_setting;
    api.party_rules_publish = host_rules_publish;
    api.party_rules_read = host_rules_read;
    api.party_rules_text = host_rules_text;
    api.on_party_rules = host_on_rules;
    api.party_rules_deliver = host_rules_deliver;
    api.party_replay = host_replay;
    api.party_replaying = host_replaying;
    return api;
}

void* hook(const std::string& name) {
    for (const Taken& t : g_hooks) {
        if (t.name == name) {
            return t.replacement;
        }
    }

    return nullptr;
}

openrac_mod_load_fn g_load;
openrac_mod* g_handle;

// Loads the mod on a disc with the settings given; true when it loaded.
bool load_with(const char* version) {
    g_hooks.clear();
    g_failed.clear();
    g_disc = version;
    openrac_api api = make_api("rac1", version);
    static openrac_api kept;
    kept = api;
    return g_load(&kept, g_handle) == 0;
}

// ---- A level laid out: placed enemies, a gameplay file's moby section and pvar table ----

constexpr std::uint32_t kHeader = 0x00400000u;  // the gameplay file
constexpr std::uint32_t kBase = 0x00500000u;    // the moby array
constexpr std::uint32_t kPlacedPvars = 0x00480000u;

struct Placed {
    std::int16_t cls;
    std::uint8_t group;
    std::int32_t flags;
    std::uint32_t pvar_size;
};

// The gameplay file's moby links (+0x50): {pvar block, offset in it} and the moby index the field
// holds after the load (-1: none).
struct Link {
    std::int32_t block;
    std::uint32_t offset;
    std::int32_t target;
};

void lay_level(const std::vector<Placed>& placed, int n2, const std::vector<Link>& links = {}) {
    const Disc& d = disc();
    std::memset(g_mem + kHeader, 0, 0x00180000u);
    const std::uint32_t n = static_cast<std::uint32_t>(placed.size());
    const std::uint32_t spare = kBase + n * 0x100u;
    const std::uint32_t end = kBase + (n + static_cast<std::uint32_t>(n2)) * 0x100u - 0x100u;
    put<std::uint32_t>(d.pool, kBase);
    put<std::uint32_t>(d.pool + 4u, spare);
    put<std::uint32_t>(d.pool + 8u, end);
    put<std::uint32_t>(d.pool + 0x10u, end + 0x100u);
    put<std::uint32_t>(d.load_state + 4u, kHeader);
    // The header: the moby section at +0x100, the pvar table at +0x40000, no fix-ups.
    put<std::uint32_t>(kHeader + 0x44u, 0x100u);
    put<std::uint32_t>(kHeader + 0x54u, 0x40000u);
    put<std::uint32_t>(kHeader + 0x58u, 0x50000u);
    const std::uint32_t section = kHeader + 0x100u;
    put<std::uint32_t>(section, n);
    put<std::uint32_t>(section + 4u, static_cast<std::uint32_t>(n2));
    std::uint32_t pv = kPlacedPvars;

    for (std::uint32_t i = 0; i < n; ++i) {
        const std::uint32_t rec = section + 0x10u + i * 0x88u;
        put<std::uint32_t>(rec, 0x88u);
        put<std::int32_t>(rec + 8u, placed[i].flags);
        put<std::int32_t>(rec + 0x58u, static_cast<std::int32_t>(i));
        put<std::uint32_t>(kHeader + 0x40000u + 8u * i, pv);
        put<std::uint32_t>(kHeader + 0x40000u + 8u * i + 4u, placed[i].pvar_size);
        const std::uint32_t m = kBase + i * 0x100u;
        put<std::int16_t>(m + 0xA6u, placed[i].cls);
        g_mem[m + 0x21] = placed[i].group;
        put<std::uint32_t>(m + 0x78u, pv);
        put<float>(m + 0x10u, 10.0f + static_cast<float>(i) * 20.0f);
        put<float>(m + 0x14u, 5.0f);
        put<float>(m + 0x18u, 1.5f);
        put<std::int16_t>(m + 0xB2u, static_cast<std::int16_t>(i));
        g_mem[m + 0x20] = 0;

        for (std::uint32_t b = 0; b < placed[i].pvar_size; ++b) {
            g_mem[pv + b] = static_cast<std::uint8_t>(i + b);
        }

        pv += (placed[i].pvar_size + 0xFu) & ~0xFu;
    }

    if (!links.empty()) {
        put<std::uint32_t>(kHeader + 0x50u, 0x60000u);
        std::uint32_t q = kHeader + 0x60000u;

        for (const Link& l : links) {
            put<std::int32_t>(q, l.block);
            put<std::uint32_t>(q + 4u, l.offset);
            const std::uint32_t block = get<std::uint32_t>(kHeader + 0x40000u + 8u * l.block);
            put<std::int32_t>(block + l.offset, l.target);
            q += 8u;
        }

        put<std::int32_t>(q, -1);
    }

    g_mem[spare + 0x20] = 0xFF;
    g_created = g_deleted = g_built = 0;
}

int free_slots() {
    const std::uint32_t spare = pool_word(1), end = pool_word(2);
    int free = 0;

    for (std::uint32_t m = spare; m < end; m += 0x100u) {
        if (g_mem[m + 0x20] == 0xFF) {
            return free + static_cast<int>((end - m) / 0x100u);
        }

        free += g_mem[m + 0x20] >= 0xFE;
    }

    return free;
}

using LoadFn = std::uint32_t (*)(std::int32_t);

}  // namespace

int main(int argc, char** argv) {
    CHECK(argc == 2);
    void* lib = open_library(argv[1]);
    CHECK(lib != nullptr);
    auto query = (openrac_mod_query_fn)symbol(lib, OPENRAC_MOD_QUERY);
    g_load = (openrac_mod_load_fn)symbol(lib, OPENRAC_MOD_LOAD);
    CHECK(query != nullptr && g_load != nullptr);
    openrac_mod_info info;
    std::memset(&info, 0, sizeof info);
    info.size = sizeof info;
    query(&info);
    // The interface its manifest names (1.12), whatever the SDK it was built with.
    CHECK(info.api_major == OPENRAC_MOD_API_MAJOR && info.api_minor == 12);
    CHECK(std::strcmp(info.id, "difficulty") == 0 && std::strcmp(info.version, "1.6.0") == 0);
    g_mem = static_cast<std::uint8_t*>(std::calloc(1, kMemory));
    CHECK(g_mem != nullptr);
    g_handle = reinterpret_cast<openrac_mod*>(&info);

    // A game it is not for, an unknown disc: refused with a reason, before any hook.
    openrac_api api = make_api("rac3", "ntsc");
    CHECK(
        g_load(&api, g_handle) != 0 && g_failed.find("rac3") != std::string::npos && g_hooks.empty()
    );
    CHECK(!load_with("jp") && g_failed.find("jp") != std::string::npos && g_hooks.empty());

    // An OpenRAC without the level load's hook point: refused, naming it.
    g_refuse_hook = "rac1.level.load_gameplay";
    CHECK(!load_with("pal") && g_failed.find("Level_LoadGameplay") != std::string::npos);
    // Without an enemy's update: loads, that class at its own speed.
    g_refuse_hook = kUpdateHooks[0];
    CHECK(load_with("ntsc") && g_failed.empty());
    g_refuse_hook.clear();

    // Both discs: the six hook points with their signatures, each enemy update and the orb's.
    static const char* const kPoints[][2] = {
        {"rac1.player.take_damage", "void(i32)"},
        {"rac1.combat.get_hit", "u32(u32,i32,i32)"},
        {"rac1.weapon.take_ammo", "i32(i32,i32)"},
        {"rac1.moby.record_death", "void(u32,i32,i32)"},
        {"rac1.level.load_gameplay", "u32(i32)"},
        {"rac1.player.approach_speed", "void(f32,f32)"},
        {"rac1.moby.nanotech_ball.update", "void(u32)"},
    };
    const std::size_t updates = sizeof kUpdateHooks / sizeof kUpdateHooks[0];

    for (const char* version : {"ntsc", "pal"}) {
        CHECK(load_with(version) && g_failed.empty());
        CHECK(g_hooks.size() == 7 + updates);

        for (const auto& p : kPoints) {
            bool found = false;

            for (const Taken& t : g_hooks) {
                found |= t.name == p[0] && t.signature == p[1];
            }

            CHECK(found);
        }
    }

    const Disc& d = disc();
    auto take_damage = (void (*)(std::int32_t))hook("rac1.player.take_damage");
    auto get_hit =
        (std::uint32_t (*)(std::uint32_t, std::int32_t, std::int32_t))hook("rac1.combat.get_hit");
    auto take_ammo = (std::int32_t (*)(std::int32_t, std::int32_t))hook("rac1.weapon.take_ammo");
    auto record_death =
        (void (*)(std::uint32_t, std::int32_t, std::int32_t))hook("rac1.moby.record_death");
    auto load_gameplay = (LoadFn)hook("rac1.level.load_gameplay");
    auto approach = (void (*)(float, float))hook("rac1.player.approach_speed");
    auto update = (void (*)(std::uint32_t))hook(kUpdateHooks[0]);
    CHECK(
        take_damage && get_hit && take_ammo && record_death && load_gameplay && approach && update
    );

    // ---- Every slider at 1.0: the game's calls, as they were ----
    g_damage_calls.clear();

    for (int i = 0; i < 5; ++i) {
        take_damage(1);
    }

    take_damage(0);
    CHECK(g_damage_calls == (std::vector<int>{1, 1, 1, 1, 1, 0}));
    const std::uint32_t ring = d.hit_ring, enemy = 0x00600000u;
    put<std::int16_t>(enemy + 0xA6u, 427);  // a Blarg trooper
    put<float>(ring + 3u * 0x40u + 0x2Cu, 1.0f);
    g_hit_returned = ring + 3u * 0x40u;
    CHECK(
        get_hit(enemy, 0x330000, 0) == g_hit_returned && get<float>(g_hit_returned + 0x2Cu) == 1.0f
    );
    g_ammo_calls.clear();
    CHECK(take_ammo(-1, 1) == 1 && take_ammo(5, 1) == 1);
    CHECK(g_ammo_calls == (std::vector<std::pair<int, int>>{{-1, 1}, {5, 1}}));
    const std::uint32_t crate = 0x00610000u;
    put<std::int16_t>(crate + 0xB4u, 12);
    put<std::int16_t>(crate + 0xB6u, 7);
    record_death(crate, 0x100, 0);
    CHECK(g_bolts_seen[0] == 12 && g_bolts_seen[1] == 7);
    put<float>(d.hero + 0x190u, 0.1f);
    approach(0.25f, 0.5f);
    CHECK(g_approach_seen[0] == 0.25f && g_approach_seen[1] == 0.5f && g_approach_seen[2] == 0.1f);
    put<float>(d.tick + 12u, 0.02f);
    put<float>(enemy + 0x58u, 1.0f);
    g_loop.clear();
    update(enemy);
    CHECK(g_tick_seen == 0.02f && g_loop == "U" && get<float>(enemy + 0x58u) == 1.0f);

    // The items' table and the level: as they were.
    for (std::uint32_t id = 0; id < 37; ++id) {
        put<std::int32_t>(d.item_table + id * 0x18u, 1000 + static_cast<std::int32_t>(id));
        put<std::uint16_t>(d.item_table + id * 0x18u + 8u, id % 3 ? 4 : 0);
        put<std::uint16_t>(d.item_table + id * 0x18u + 0xEu, id % 3 ? 40 : 0);
    }

    lay_level(std::vector<Placed>(50, Placed{427, 0xFF, 0, 0x40}), 256);
    CHECK(load_gameplay(1) == 0x00123450u && g_created == 0 && g_deleted == 0);
    CHECK(
        get<std::int32_t>(d.item_table + 2u * 0x18u) == 1002
        && get<std::uint16_t>(d.item_table + 2u * 0x18u + 0xEu) == 40
    );

    // ---- The sliders moved ----
    g_floats =
        {{"damage_taken", 2.0},
         {"damage_dealt", 2.0},
         {"ammo_use", 2.0},
         {"bolts", 2.0},
         {"player_speed", 1.5},
         {"enemy_speed", 2.0},
         {"weapon_cost", 2.0},
         {"max_ammo", 0.5},
         {"ammo_cost", 3.0}};
    CHECK(load_with("pal"));
    take_damage = (void (*)(std::int32_t))hook("rac1.player.take_damage");
    get_hit =
        (std::uint32_t (*)(std::uint32_t, std::int32_t, std::int32_t))hook("rac1.combat.get_hit");
    take_ammo = (std::int32_t (*)(std::int32_t, std::int32_t))hook("rac1.weapon.take_ammo");
    record_death =
        (void (*)(std::uint32_t, std::int32_t, std::int32_t))hook("rac1.moby.record_death");
    load_gameplay = (LoadFn)hook("rac1.level.load_gameplay");
    approach = (void (*)(float, float))hook("rac1.player.approach_speed");
    update = (void (*)(std::uint32_t))hook(kUpdateHooks[0]);
    // Two cells a hit.
    g_damage_calls.clear();
    take_damage(1);
    CHECK(g_damage_calls == (std::vector<int>{1, 1}));
    // Twice the damage, once however often the hit is read; a new hit is scaled again.
    put<float>(g_hit_returned + 0x2Cu, 1.5f);
    get_hit(enemy, 0x330000, 1);
    get_hit(enemy, 0x330000, 1);
    CHECK(get<float>(g_hit_returned + 0x2Cu) == 3.0f);
    put<float>(g_hit_returned + 0x2Cu, 1.5f);
    get_hit(enemy, 0x330000, 0);
    CHECK(get<float>(g_hit_returned + 0x2Cu) == 3.0f);
    // The hero's hits and an excluded class's are not this slider's.
    const std::uint32_t hero_moby = 0x00620000u, mine = 0x00630000u;
    put<std::uint32_t>(d.hero + 0x2080u, hero_moby);
    put<float>(g_hit_returned + 0x2Cu, 1.0f);
    get_hit(hero_moby, 1, 0);
    CHECK(get<float>(g_hit_returned + 0x2Cu) == 1.0f);
    put<std::int16_t>(mine + 0xA6u, 74);
    get_hit(mine, 0x330000, 0);
    CHECK(get<float>(g_hit_returned + 0x2Cu) == 1.0f);
    // Two rounds a shot; the last round still fires; an empty gun gets the game's answer.
    put<std::int32_t>(d.item_in_hand, 6);
    put<std::int32_t>(d.ammo + 6u * 4u, 5);
    g_ammo_calls.clear();
    take_ammo(-1, 1);
    put<std::int32_t>(d.ammo + 6u * 4u, 1);
    take_ammo(-1, 1);
    put<std::int32_t>(d.ammo + 6u * 4u, 0);
    take_ammo(-1, 1);
    CHECK(g_ammo_calls == (std::vector<std::pair<int, int>>{{-1, 2}, {-1, 1}, {-1, 1}}));
    // Twice the bolts.
    put<std::int16_t>(crate + 0xB4u, 12);
    put<std::int16_t>(crate + 0xB6u, 7);
    record_death(crate, 0x100, 0);
    CHECK(g_bolts_seen[0] == 24 && g_bolts_seen[1] == 14);
    // The game's own counts back after the call: a second death of it is scaled from them again.
    CHECK(get<std::int16_t>(crate + 0xB4u) == 12 && get<std::int16_t>(crate + 0xB6u) == 7);
    record_death(crate, 0x100, 0);
    CHECK(g_bolts_seen[0] == 24 && g_bolts_seen[1] == 14);
    // Ratchet toward one and a half times his target, as fast; the target put back.
    approach(0.25f, 0.5f);
    CHECK(std::fabs(g_approach_seen[2] - 0.15f) < 1e-6f && g_approach_seen[0] == 0.375f);
    CHECK(get<float>(d.hero + 0x190u) == 0.1f);
    // An enemy at twice the speed: two ticks of its own each game tick, the second run as the
    // game's moby loop runs one (bounds, animation step, update). Nothing of a tick is scaled: the
    // clock and the animation's speed are the game's, so an attack on an exact frame still fires.
    put<float>(enemy + 0x58u, 1.0f);
    put<std::int32_t>(d.draw_count, 0);
    g_loop.clear();
    update(enemy);
    CHECK(g_loop == "URAU" && g_tick_seen == 0.02f && get<float>(d.tick + 12u) == 0.02f);
    CHECK(get<float>(enemy + 0x58u) == 1.0f);
    // The frame draws it once: only the last run's draw callbacks are kept.
    CHECK(draws_of(enemy) == 1);
    g_loop.clear();
    update(enemy);
    CHECK(g_loop == "URAU" && get<float>(enemy + 0x58u) == 1.0f);
    // An excluded class (the turrets the player rides on Gaspar and Hoven): the game's one call.
    const std::uint32_t ridden = 0x00640000u;
    put<std::int16_t>(ridden + 0xA6u, 1201);
    g_loop.clear();
    update(ridden);
    CHECK(g_loop == "U");
    // The items' table: from the level's own values at each load, never twice.
    lay_level(std::vector<Placed>(10, Placed{427, 0xFF, 0, 0x40}), 256);
    load_gameplay(1);
    load_gameplay(1);
    CHECK(get<std::int32_t>(d.item_table + 2u * 0x18u) == 2004);
    CHECK(
        get<std::uint16_t>(d.item_table + 2u * 0x18u + 8u) == 12
        && get<std::uint16_t>(d.item_table + 2u * 0x18u + 0xEu) == 20
    );
    CHECK(
        get<std::uint16_t>(d.item_table + 3u * 0x18u + 8u) == 0
        && get<std::uint16_t>(d.item_table + 3u * 0x18u + 0xEu) == 0
    );

    // ---- Enemies at half the speed: a tick of their own every other game tick ----
    g_floats = {{"enemy_speed", 0.5}};
    CHECK(load_with("pal"));
    update = (void (*)(std::uint32_t))hook(kUpdateHooks[0]);
    put<float>(enemy + 0x58u, 1.0f);
    std::string ticks;
    float held[4];

    // Four game ticks: it runs, skips, runs, skips; before each skipped tick its animation is
    // held still (the loop steps it before the update), and given back in the skipped tick.
    std::string drawn;
    for (int i = 0; i < 4; ++i) {
        g_loop.clear();
        put<std::int32_t>(disc().draw_count, 0);
        update(enemy);
        ticks += g_loop.empty() ? "-" : g_loop;
        held[i] = get<float>(enemy + 0x58u);
        drawn += std::to_string(draws_of(enemy));
    }

    CHECK(ticks == "U-U-");
    // A skipped tick still draws what its last run drew (a beam does not blink).
    CHECK(drawn == "1111");
    CHECK(held[0] == 0.0f && held[1] == 1.0f && held[2] == 0.0f && held[3] == 1.0f);
    // A hold its update never ends (the moby left the update range) is ended two frames on.
    update(enemy);
    CHECK(get<float>(enemy + 0x58u) == 0.0f);
    for (int i = 0; i < 3; ++i) {
        g_frame(g_frame_user);
    }
    CHECK(get<float>(enemy + 0x58u) == 1.0f);

    // ---- The enemy count: within the pool's budget ----
    g_floats = {{"enemy_count", 4.0}};
    CHECK(load_with("pal"));
    load_gameplay = (LoadFn)hook("rac1.level.load_gameplay");
    // 120 troopers asking three copies each: 95 slots of 255 may go, 160 stay free.
    lay_level(std::vector<Placed>(120, Placed{427, 0xFF, 0, 0x60}), 256);
    load_gameplay(1);
    CHECK(g_created == 255 - difficulty::kPoolReserve && g_built == g_created);
    CHECK(free_slots() >= difficulty::kPoolReserve);
    // A copy: the original's class and pvars (its own slot's), beside it, no save id, no bolts.
    const std::uint32_t spare = pool_word(1);
    CHECK(
        get<std::int16_t>(spare + 0xA6u) == 427 && get<std::uint16_t>(spare + 0xB2u) == 0xFFFF
        && g_mem[spare + 0xB1] == 0xFE
    );
    CHECK(get<std::uint32_t>(spare + 0x78u) == get<std::uint32_t>(d.pool + 0x10u));
    CHECK(std::memcmp(g_mem + get<std::uint32_t>(spare + 0x78u), g_mem + kPlacedPvars, 0x60) == 0);
    const float dx = get<float>(spare + 0x10u) - 10.0f, dy = get<float>(spare + 0x14u) - 5.0f;
    CHECK(std::sqrt(dx * dx + dy * dy) >= 2.4f && std::sqrt(dx * dx + dy * dy) <= 4.1f);
    CHECK(get<float>(spare + 0x18u) == 1.5f);  // the original's height over the floor
    // Large pvars: room from the pool's tail, which CreateMoby then never hands out.
    lay_level(std::vector<Placed>(40, Placed{427, 0xFF, 0, 0x210}), 256);
    const std::uint32_t end_before = pool_word(2);
    load_gameplay(1);
    CHECK(g_created > 0 && pool_word(2) < end_before);
    CHECK(free_slots() >= difficulty::kPoolReserve);
    const std::uint32_t spare40 = pool_word(1);
    const std::uint32_t pv = get<std::uint32_t>(spare40 + 0x78u);
    CHECK(pv >= get<std::uint32_t>(d.pool + 0x10u) + (pool_word(2) - spare40) / 2u);
    CHECK(std::memcmp(g_mem + pv, g_mem + kPlacedPvars, 0x210) == 0);
    // The flags of the discs' own records: nearly every enemy is in play before its mission is
    // done (1), after it (2) or both (3), and is copied all the same, with its mission.
    lay_level(
        {Placed{427, 0xFF, 1, 0x40}, Placed{427, 0xFF, 2, 0x40}, Placed{427, 0xFF, 3, 0x40}}, 256
    );
    g_mem[kBase + 0xB0] = 4;
    load_gameplay(1);
    CHECK(g_created == 9);
    {
        const std::uint32_t first = pool_word(1);
        CHECK(g_mem[first + 0xB0] == 4 && g_mem[first + 0xB1] == 0xFE);
    }
    // A link field left at -1 names no moby: copied. One naming a moby: neither is copied.
    lay_level(
        {Placed{427, 0xFF, 3, 0x40}, Placed{427, 0xFF, 3, 0x40}, Placed{427, 0xFF, 3, 0x40}},
        256,
        {Link{0, 0x10, -1}, Link{1, 0x10, 2}}
    );
    load_gameplay(1);
    CHECK(g_created == 3);
    CHECK(get<std::int16_t>(pool_word(1) + 0xA6u) == 427);
    {
        // All three copies are of the first: the same pvars.
        bool all_first = true;

        for (std::uint32_t m = pool_word(1); m < pool_word(1) + 3u * 0x100u; m += 0x100u) {
            const std::uint8_t* pv = g_mem + get<std::uint32_t>(m + 0x78u);
            all_first = all_first && std::memcmp(pv, g_mem + kPlacedPvars, 0x40) == 0;
        }

        CHECK(all_first);
    }
    // Waves, bosses, turrets and mines: never copied.
    lay_level(
        {Placed{427, 3, 0, 0x40},
         Placed{1130, 0xFF, 0, 0x40},
         Placed{29, 0xFF, 0, 0x40},
         Placed{74, 0xFF, 0, 0x40}},
        256
    );
    load_gameplay(1);
    CHECK(g_created == 0);
    // Gaspar: none at all.
    g_level = 9;
    lay_level(std::vector<Placed>(20, Placed{427, 0xFF, 0, 0x40}), 256);
    load_gameplay(1);
    CHECK(g_created == 0);
    g_level = 3;

    // Below 1: about that share of the free-roaming enemies left out, the same each time.
    g_floats = {{"enemy_count", 0.5}};
    CHECK(load_with("pal"));
    load_gameplay = (LoadFn)hook("rac1.level.load_gameplay");
    std::vector<Placed> mix(200, Placed{427, 0xFF, 0, 0x40});
    mix[0] = Placed{427, 2, 0, 0x40};
    mix[1] = Placed{1130, 0xFF, 0, 0x40};
    lay_level(mix, 256);
    load_gameplay(1);
    const int first = g_deleted;
    CHECK(first > 60 && first < 140 && g_mem[kBase + 0x20] == 0 && g_mem[kBase + 0x120] == 0);
    lay_level(mix, 256);
    load_gameplay(1);
    CHECK(g_deleted == first);

    // Chaos: each level's values from the seed, the same for the same seed.
    g_floats.clear();
    g_strings = {{"seed", "0A1B2C3D"}};
    g_bools["chaos"] = 1;
    CHECK(load_with("ntsc") && g_failed.empty());

    // A party. The host's game publishes what it plays by, its blank seed resolved: enemy count 2
    // here, Chaos off.
    g_bools.clear();
    g_strings.clear();
    g_floats = {{"enemy_count", 2.0}, {"bolts", 3.0}};
    g_publishes = 0;
    CHECK(load_with("pal") && g_publishes == 1);
    difficulty::PartyRules host;
    CHECK(
        difficulty::decode_party_rules(
            g_published.data(), static_cast<std::uint32_t>(g_published.size()), host
        )
    );
    CHECK(
        host.seed != 0 && host.sliders[difficulty::kEnemyCount] == 2.0
        && host.sliders[difficulty::kBolts] == 3.0 && !host.chaos
    );
    CHECK(g_published_text == "Enemy count x2\nBolts x3");
    const std::vector<std::uint8_t> host_bytes = g_published;
    load_gameplay = (LoadFn)hook("rac1.level.load_gameplay");
    record_death =
        (void (*)(std::uint32_t, std::int32_t, std::int32_t))hook("rac1.moby.record_death");
    lay_level(std::vector<Placed>(8, Placed{427, 0xFF, 0, 0x40}), 256);
    load_gameplay(1);
    CHECK(g_created > 0);

    // A member, with its own sliders at 1.0 here: the host's count makes no copies of its own and
    // leaves nothing out, and its bolts are the host's, not this game's.
    g_floats.clear();
    g_bools = {{"chaos_notice", 1}};
    g_notices.clear();
    CHECK(load_with("pal"));
    load_gameplay = (LoadFn)hook("rac1.level.load_gameplay");
    record_death =
        (void (*)(std::uint32_t, std::int32_t, std::int32_t))hook("rac1.moby.record_death");
    g_rules_fn(g_rules_user, host_bytes.data(), static_cast<std::uint32_t>(host_bytes.size()));
    lay_level(std::vector<Placed>(8, Placed{427, 0xFF, 0, 0x40}), 256);
    load_gameplay(1);
    CHECK(g_created == 0 && g_deleted == 0);
    put<std::int16_t>(kBase + 0xB4u, 10);
    put<std::int16_t>(kBase + 0xB6u, 0);
    record_death(kBase, 0, 0);
    CHECK(g_bolts_seen[0] == 30);
    // A respawn, the same load again: still none of its own.
    lay_level(std::vector<Placed>(8, Placed{427, 0xFF, 0, 0x40}), 256);
    load_gameplay(1);
    CHECK(g_created == 0 && g_deleted == 0);
    // Removals below 1 are the host's too.
    difficulty::PartyRules fewer = host;
    fewer.sliders[difficulty::kEnemyCount] = 0.5;
    const std::vector<std::uint8_t> bytes = difficulty::encode_party_rules(fewer);
    g_rules_fn(g_rules_user, bytes.data(), static_cast<std::uint32_t>(bytes.size()));
    lay_level(std::vector<Placed>(200, Placed{427, 0xFF, 0, 0x40}), 256);
    load_gameplay(1);
    CHECK(g_created == 0 && g_deleted == 0);
    // The host's event (Bolt rain: x3, to at most x8) holds here until the host ends it; one that
    // never ends (a host that took over passes the rules on as they were) is ended after twice an
    // event's length.
    difficulty::PartyRules raining = host;
    raining.event = 6;
    const std::vector<std::uint8_t> rain = difficulty::encode_party_rules(raining);
    g_rules_fn(g_rules_user, rain.data(), static_cast<std::uint32_t>(rain.size()));
    put<float>(disc().tick + 12u, 0.05f);
    const auto bolts_now = [&] {
        put<std::int16_t>(kBase + 0xB4u, 10);
        put<std::int16_t>(kBase + 0xB6u, 0);
        record_death(kBase, 0, 0);
        return g_bolts_seen[0];
    };
    CHECK(bolts_now() == 80);
#if defined(OPENRAC_CARD_BOLT)
    // The card's bar: full as the host's event comes, half after half an event's time (0.05 s a
    // frame), empty past it.
    g_frame(g_frame_user);
    CHECK(g_card_bar > 0.99f);
    for (int i = 0; i < 449; ++i) {
        g_frame(g_frame_user);
    }
    CHECK(g_card_bar > 0.49f && g_card_bar < 0.51f);
    const int played = 450;
#else
    const int played = 0;
#endif
    for (int i = played; i < 1700; ++i) {
        g_frame(g_frame_user);
    }
    // The member's card names the host's event.
    CHECK(bolts_now() == 80 && g_notice == shown(6));
    // Ended here: "back to normal" for a few seconds (0.05 s a frame), then no card.
    for (int i = 0; i < 200 && g_notices.size() < 2; ++i) {
        g_frame(g_frame_user);
    }
    CHECK(bolts_now() == 30 && g_notice == shown(-1));
    for (int i = 0; i < 70; ++i) {
        g_frame(g_frame_user);
    }
    CHECK(g_notice == shown(-1));
    for (int i = 0; i < 20; ++i) {
        g_frame(g_frame_user);
    }
    CHECK(g_notice.empty() && g_notices.size() == 3);
    g_rules_fn(g_rules_user, host_bytes.data(), static_cast<std::uint32_t>(host_bytes.size()));
    // The host left and this game took over (0 bytes, not null): it publishes the party's rules as
    // its own and makes the copies from the next level on.
    const int publishes = g_publishes;
    static const std::uint8_t kTakeOver = 0;
    g_rules_fn(g_rules_user, &kTakeOver, 0);
    CHECK(g_publishes == publishes + 1);
    difficulty::PartyRules taken;
    CHECK(
        difficulty::decode_party_rules(
            g_published.data(), static_cast<std::uint32_t>(g_published.size()), taken
        )
    );
    CHECK(
        taken.seed == host.seed && taken.sliders[difficulty::kEnemyCount] == 2.0
        && taken.sliders[difficulty::kBolts] == 3.0
    );
    lay_level(std::vector<Placed>(8, Placed{427, 0xFF, 0, 0x40}), 256);
    load_gameplay(1);
    CHECK(g_created > 0);
    // The party gone: this game's own settings again, here retail.
    g_rules_fn(g_rules_user, nullptr, 0);
    lay_level(std::vector<Placed>(8, Placed{427, 0xFF, 0, 0x40}), 256);
    load_gameplay(1);
    CHECK(g_created == 0 && g_deleted == 0);
    put<std::int16_t>(kBase + 0xB4u, 10);
    record_death(kBase, 0, 0);
    CHECK(g_bolts_seen[0] == 10);
    // Mutation: without the host's rules, a member's own enemy count would make its copies.
    g_floats = {{"enemy_count", 2.0}};
    CHECK(load_with("pal"));
    load_gameplay = (LoadFn)hook("rac1.level.load_gameplay");
    lay_level(std::vector<Placed>(8, Placed{427, 0xFF, 0, 0x40}), 256);
    load_gameplay(1);
    CHECK(g_created > 0);

    std::free(g_mem);
    std::printf("difficulty_load_test: ok\n");
    return 0;
}
