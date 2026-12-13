// SPDX-License-Identifier: GPL-3.0-or-later
// The cheats mod's library as the port loads it in Going Commando (rac2), adapted from
// tests/rac1/load_test.cpp's host: it reports its id and interface, refuses another game and an
// unknown disc, takes its hook points with their signatures on every disc and adds the pause
// menu's Cheats page; with every cheat off each hook calls the game's function as it was called;
// with them on (from the settings, the page or the overlay) hits take nothing, shots take
// nothing, every vendor price is 0, bolts and weapon experience count many times, hits deal many
// times their damage, movement is many times as fast, a jump rises many times as high, and the
// buttons refill, give, give every weapon and gadget, Mega-upgrade every weapon and unlock every
// planet; the HUD's line follows the cheats and the level loads; and with no room in the pause
// menu it still loads.
//
// Run with the library's path: cheats_rac2_load_test <cheats.dylib|.so|.dll>.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "discs.h"
#include "openrac/openrac_mod.h"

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

namespace fs = std::filesystem;

namespace {

constexpr std::uint32_t kMemory = 0x00400000u;
std::uint8_t* g_mem;
std::string g_failed;
std::vector<std::string> g_warnings;
const char* g_disc = "ntsc2";
std::map<std::string, int> g_bools;
std::map<std::string, std::string> g_strings;

const cheats::rac2::Disc& disc() {
    for (const auto& d : cheats::rac2::kDiscs) {
        if (std::strcmp(g_disc, d.version) == 0) {
            return d;
        }
    }
    return cheats::rac2::kDiscs[0];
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

int g_bolts;
int g_bolt_value = 5;
std::vector<int> g_damage_calls;
std::vector<std::pair<int, int>> g_ammo_calls;
int g_bolt_calls;

void game_take_damage(int32_t n) {
    g_damage_calls.push_back(n);
}

int32_t game_take_ammo(int32_t item, int32_t amount) {
    g_ammo_calls.push_back({item, amount});
    return amount == 0 ? 1 : 0;  // a shot of 0 rounds goes; any other is too much here
}

void game_collect_bolt(std::uint32_t) {
    ++g_bolt_calls;
    g_bolts += g_bolt_value;
}

// The vendor's own price for whatever is under the cursor, free vendor off.
int32_t g_vendor_price_base = 42;
int g_vendor_price_calls = 0;

int32_t game_vendor_price() {
    ++g_vendor_price_calls;
    return g_vendor_price_base;
}

// Each call the damage multiplier's hook let through: the victim, and the damage the request held
// at that moment (scaled, if the multiplier was on, since the mod scales it before the call).
std::vector<std::pair<std::uint32_t, float>> g_hits;

void game_post_hit(std::uint32_t victim, std::uint32_t request) {
    g_hits.push_back({victim, get<float>(request + cheats::rac2::kHitDamage)});
}

// Each item id given.
std::vector<int32_t> g_given;

void game_item_give(int32_t id) {
    g_given.push_back(id);
}

// Each level unlocked.
std::vector<int32_t> g_unlocked;

void game_planet_unlock(int32_t level) {
    g_unlocked.push_back(level);
}

// The save's own platinum bolts total, none of this mod's giving.
int32_t g_platinum_base = 7;

int32_t game_platinum_count() {
    return g_platinum_base;
}

// Each call the movement speed multiplier's hook let through: up, down, and the hero's target
// ground speed as the call saw it (scaled, if the multiplier was on, since the mod scales it
// before the call).
std::vector<std::array<float, 3>> g_speed_calls;

void game_approach_speed(float up, float down) {
    g_speed_calls.push_back({up, down, get<float>(disc().hero + cheats::rac2::kHeroTargetSpeed)});
}

// The hero's own vertical velocity offset (discs.h's kHeroVelocity, the z of x, y, z).
constexpr std::uint32_t kVerticalOffset = cheats::rac2::kHeroVelocity + 8u;

// Simulates one tick's own physics on the hero's vertical velocity: a fresh jump (a big rise) when
// armed, else gravity's own small, steady pull.
bool g_simulate_jump = false;
constexpr float kJumpImpulse = 6.0f;    // comfortably past kJumpThreshold's 2.0
constexpr float kGravityPull = 0.3f;    // comfortably under it: a normal tick's own change
int g_hero_update_calls = 0;

void game_hero_update() {
    ++g_hero_update_calls;
    const float vz = get<float>(disc().hero + kVerticalOffset);
    put<float>(disc().hero + kVerticalOffset, g_simulate_jump ? kJumpImpulse : vz - kGravityPull);
}

// ---- The host ----

struct Taken {
    std::string name;
    std::string signature;
    void* replacement;
};

std::vector<Taken> g_hooks;
openrac_frame_fn g_frame;
void* g_frame_user;

struct Page {
    openrac_ui_fn fn;
    void* user;
};

std::vector<Page> g_pages;
std::vector<std::string> g_pause_items;
bool g_refuse_pause;
int g_sounds;

// What the last ui_set put on a page.
struct Shown {
    std::string title;
    std::vector<std::string> labels;
    std::vector<std::uint32_t> choices;
};

Shown g_shown;
openrac_play_status g_play;
int g_hud_calls;
std::string g_hud_text;

void host_log(openrac_mod*, int level, const char* text) {
    std::printf("[%d] cheats: %s\n", level, text);

    // A warning, kept for the checks.
    if (level == OPENRAC_LOG_WARN) {
        g_warnings.push_back(text);
    }
}

void host_fail(openrac_mod*, const char* reason) {
    g_failed = reason;
}

int setting_bool(openrac_mod*, const char* key) {
    const auto it = g_bools.find(key);
    return it == g_bools.end() ? 0 : it->second;
}

int64_t setting_int(openrac_mod*, const char*) {
    return 0;
}

double setting_float(openrac_mod*, const char*) {
    return 0.0;
}

const char* setting_string(openrac_mod*, const char* key) {
    const auto it = g_strings.find(key);
    return it == g_strings.end() ? "" : it->second.c_str();
}

// The pad callback the mod gave, and a report of the first pad sent to it as the port does.
openrac_pad_fn g_pad;
void* g_pad_user;

int host_on_pad(openrac_mod*, openrac_pad_fn fn, void* user) {
    g_pad = fn;
    g_pad_user = user;
    return 0;
}

// Sends the mod a report of pad 0: `held` the buttons held (the report's word has them clear) and
// the left stick at (x, y), 0x7F at rest.
void pad_report(unsigned held, int x = 0x7F, int y = 0x7F) {
    std::uint8_t report[18];
    std::memset(report, 0x7F, sizeof report);
    const unsigned word = ~held & 0xFFFFu;
    report[0] = static_cast<std::uint8_t>(word & 0xFF);
    report[1] = static_cast<std::uint8_t>(word >> 8);
    report[4] = static_cast<std::uint8_t>(x);
    report[5] = static_cast<std::uint8_t>(y);
    g_pad(g_pad_user, 0, report, static_cast<int>(sizeof report));
}

constexpr unsigned kRight = 1u << 5;
constexpr unsigned kLeft = 1u << 7;
constexpr unsigned kCross = 1u << 14;

int host_hook(
    openrac_mod*, const char* name, const char* signature, void* replacement, void** original
) {
    g_hooks.push_back({name, signature, replacement});
    const std::string n = name;

    // Each hook point the mod may take: the game's function behind it.
    if (n == "rac2.player.take_damage") {
        *original = reinterpret_cast<void*>(&game_take_damage);
    } else if (n == "rac2.weapon.take_ammo") {
        *original = reinterpret_cast<void*>(&game_take_ammo);
    } else if (n == "rac2.vendor.price") {
        *original = reinterpret_cast<void*>(&game_vendor_price);
    } else if (n == "rac2.bolt.collect") {
        *original = reinterpret_cast<void*>(&game_collect_bolt);
    } else if (n == "rac2.combat.post_hit") {
        *original = reinterpret_cast<void*>(&game_post_hit);
    } else if (n == "rac2.item.give") {
        *original = reinterpret_cast<void*>(&game_item_give);
    } else if (n == "rac2.planet.unlock") {
        *original = reinterpret_cast<void*>(&game_planet_unlock);
    } else if (n == "rac2.collectibles.platinum_count") {
        *original = reinterpret_cast<void*>(&game_platinum_count);
    } else if (n == "rac2.player.approach_speed") {
        *original = reinterpret_cast<void*>(&game_approach_speed);
    } else if (n == "rac2.player.update") {
        *original = reinterpret_cast<void*>(&game_hero_update);
    } else {
        return OPENRAC_HOOK_UNKNOWN;
    }

    return OPENRAC_HOOK_OK;
}

int host_on_frame(openrac_mod*, openrac_frame_fn fn, void* user) {
    g_frame = fn;
    g_frame_user = user;
    return OPENRAC_HOOK_OK;
}

openrac_gaddr identity(openrac_gaddr a) {
    return a;
}

int g_level = 3;

int host_loaded_level() {
    return g_level;
}

openrac_gaddr identity_level(int, openrac_gaddr a) {
    return a;
}

int host_ui_page(openrac_mod*, uint32_t, openrac_ui_fn fn, void* user) {
    g_pages.push_back({fn, user});
    return static_cast<int>(g_pages.size()) - 1;
}

int host_ui_main_item(openrac_mod*, const char*, const char*, int) {
    return OPENRAC_HOOK_OK;
}

int host_ui_set(openrac_mod*, int, const openrac_ui_content* content) {
    g_shown = {};
    g_shown.title = content->title;

    // Each item: its label and the choice it shows.
    for (std::uint32_t i = 0; i < content->item_count; ++i) {
        g_shown.labels.push_back(content->items[i].label);
        g_shown.choices.push_back(content->items[i].choice);
    }

    return OPENRAC_HOOK_OK;
}

int host_ui_open(openrac_mod*, int) {
    return OPENRAC_HOOK_OK;
}

int host_ui_confirm(openrac_mod*, int, const char*, uint32_t) {
    return OPENRAC_HOOK_OK;
}

int host_ui_cursor(openrac_mod*, int, int) {
    return 0;
}

int host_ui_sound(openrac_mod*, int) {
    ++g_sounds;
    return OPENRAC_HOOK_OK;
}

int host_ui_pause_item(openrac_mod*, const char* label, int) {
    // A host whose pause menu other mods filled.
    if (g_refuse_pause) {
        return OPENRAC_HOOK_UNKNOWN;
    }

    g_pause_items.push_back(label);
    return OPENRAC_HOOK_OK;
}

int host_play_status(openrac_play_status* out) {
    const std::uint32_t size = out->size;
    *out = g_play;
    out->size = size;
    return OPENRAC_HOOK_OK;
}

int host_bolts(int add) {
    g_bolts += add;
    return g_bolts;
}

// The folder the port says the mods are in (interface 1.14), "" for none.
std::string g_plugins_dir;

int host_plugins_folder(char* out, uint32_t size) {
    // No folder, or one that does not fit.
    if (g_plugins_dir.empty() || g_plugins_dir.size() + 1 > size) {
        return 0;
    }

    std::memcpy(out, g_plugins_dir.c_str(), g_plugins_dir.size() + 1);
    return static_cast<int>(g_plugins_dir.size());
}

int host_hud_text_set(openrac_mod*, const openrac_hud_text* lines, int count) {
    // Outside a level the port refuses.
    if (g_play.level < 0) {
        return OPENRAC_HOOK_UNKNOWN;
    }

    ++g_hud_calls;
    g_hud_text = count > 0 ? lines[0].text : "";
    return OPENRAC_HOOK_OK;
}

// OpenRAC's overlay menu (interface 1.10): the menu the mod made, its labels as set since, the
// presses queued for it, and the tick-boundary callback that takes them.
struct Menu {
    std::string title;
    std::vector<std::uint32_t> actions;
    std::map<std::uint32_t, std::string> labels;
    // Since 1.19: the switches' and choices' states, and the choices' values.
    std::map<std::uint32_t, int> values;
    std::map<std::uint32_t, std::vector<std::string>> choices;
};

Menu g_menu;
bool g_refuse_menu;
// The interface the fake port has: 18 for one whose menu has no switches.
std::uint32_t g_port_minor = OPENRAC_MOD_API_MINOR;
std::vector<std::uint32_t> g_presses;
openrac_tick_boundary_fn g_boundary;
void* g_boundary_user;

int host_developer_menu(
    openrac_mod*, const char* title, const openrac_developer_menu_item* items, uint32_t count
) {
    // Another mod's menu has the title.
    if (g_refuse_menu) {
        return OPENRAC_HOOK_TAKEN;
    }

    g_menu = {};
    g_menu.title = title;

    // Each item: its action and label.
    for (uint32_t i = 0; i < count; ++i) {
        g_menu.actions.push_back(items[i].action);
        g_menu.labels[items[i].action] = items[i].label;
    }

    return OPENRAC_HOOK_OK;
}

uint32_t host_take_developer_menu_action(openrac_mod*) {
    // Nothing pressed.
    if (g_presses.empty()) {
        return 0;
    }

    const uint32_t action = g_presses.front();
    g_presses.erase(g_presses.begin());
    return action;
}

int host_developer_menu_set_label(openrac_mod*, uint32_t action, const char* label) {
    g_menu.labels[action] = label;
    return OPENRAC_HOOK_OK;
}

// Whether the mod made the item.
bool menu_has(std::uint32_t action) {
    return std::find(g_menu.actions.begin(), g_menu.actions.end(), action) != g_menu.actions.end();
}

int host_developer_menu_switch(openrac_mod*, uint32_t action, int on) {
    // Not an item of the mod's.
    if (!menu_has(action)) {
        return OPENRAC_HOOK_UNKNOWN;
    }

    g_menu.values[action] = on != 0 ? 1 : 0;
    return OPENRAC_HOOK_OK;
}

int host_developer_menu_choice(
    openrac_mod*, uint32_t action, const char* const* values, uint32_t count, uint32_t index
) {
    // Not an item of the mod's, or not a value of its.
    if (!menu_has(action) || values == nullptr || index >= count) {
        return OPENRAC_HOOK_UNKNOWN;
    }

    g_menu.choices[action].assign(values, values + count);
    g_menu.values[action] = static_cast<int>(index);
    return OPENRAC_HOOK_OK;
}

int host_developer_menu_value(openrac_mod*, uint32_t action) {
    const auto value = g_menu.values.find(action);
    return value != g_menu.values.end() ? value->second : -1;
}

int host_on_tick_boundary(openrac_mod*, openrac_tick_boundary_fn fn, void* user) {
    g_boundary = fn;
    g_boundary_user = user;
    return OPENRAC_HOOK_OK;
}

// Presses an item of the overlay's menu, then runs a tick's boundary, as the port does.
void press(std::uint32_t action) {
    CHECK(g_boundary != nullptr);
    g_presses.push_back(action);
    g_boundary(g_boundary_user, 0);
}

// Turns a switch over or moves a choice as the port's menu does at once (1.19), queuing its action.
void flip(std::uint32_t action, int value) {
    g_menu.values[action] = value;
    g_presses.push_back(action);
}

openrac_api make_api(const char* game, const char* version) {
    openrac_api api;
    std::memset(&api, 0, sizeof api);
    api.size = sizeof api;
    api.api_major = OPENRAC_MOD_API_MAJOR;
    api.api_minor = g_port_minor;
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
    api.relocate_data = identity;
    api.relocate_level_data = identity_level;
    api.loaded_level = host_loaded_level;
    api.ui_page = host_ui_page;
    api.ui_main_item = host_ui_main_item;
    api.ui_set = host_ui_set;
    api.ui_open = host_ui_open;
    api.ui_confirm = host_ui_confirm;
    api.ui_cursor = host_ui_cursor;
    api.ui_sound = host_ui_sound;
    api.ui_pause_item = host_ui_pause_item;
    api.play_status = host_play_status;
    api.bolts = host_bolts;
    api.hud_text_set = host_hud_text_set;
    api.on_pad = host_on_pad;
    api.plugins_folder = host_plugins_folder;
    api.developer_menu = host_developer_menu;
    api.take_developer_menu_action = host_take_developer_menu_action;
    api.developer_menu_set_label = host_developer_menu_set_label;
    api.on_tick_boundary = host_on_tick_boundary;
    api.developer_menu_switch = host_developer_menu_switch;
    api.developer_menu_choice = host_developer_menu_choice;
    api.developer_menu_value = host_developer_menu_value;
    return api;
}

void* hook(const std::string& name) {
    // The replacement the mod gave for `name`.
    for (const Taken& t : g_hooks) {
        // This one.
        if (t.name == name) {
            return t.replacement;
        }
    }

    return nullptr;
}

openrac_mod_load_fn g_load;
openrac_mod* g_handle;

// Loads the mod on a disc with the settings given; true when it loaded.
bool load_with(const char* game, const char* version) {
    g_hooks.clear();
    g_pages.clear();
    g_pause_items.clear();
    g_warnings.clear();
    g_failed.clear();
    g_frame = nullptr;
    g_shown = {};
    g_menu = {};
    g_presses.clear();
    g_boundary = nullptr;
    g_disc = version;
    static openrac_api kept;
    kept = make_api(game, version);
    return g_load(&kept, g_handle) == 0;
}

// Sends the pause page an event.
void page_event(std::uint32_t kind, int item, int value) {
    CHECK(!g_pages.empty());
    openrac_ui_event e{};
    e.size = sizeof e;
    e.kind = kind;
    e.item = item;
    e.value = value;
    g_pages[0].fn(g_pages[0].user, 0, &e);
}

using DamageFn = void (*)(int32_t);
using AmmoFn = int32_t (*)(int32_t, int32_t);
using BoltFn = void (*)(std::uint32_t);
using VendorPriceFn = int32_t (*)();
using PostHitFn = void (*)(std::uint32_t, std::uint32_t);
using ItemGiveFn = void (*)(int32_t);
using PlanetUnlockFn = void (*)(int32_t);
using PlatinumFn = int32_t (*)();
using ApproachSpeedFn = void (*)(float, float);
using HeroUpdateFn = void (*)();

using namespace cheats::rac2;

// A scratch hit request, away from everything else lay_world puts in memory.
constexpr std::uint32_t kRequestAddr = 0x1000u;

// Item 2 owned, version record 10 (its next version record 12, a Mega's), 3 of 40. Item 5 owned,
// record 20, a gadget (no max, no next version). Item 7 not owned, record 11, 0 of 30. Ratchet at
// 4 of 8 health.
void lay_world() {
    const Disc& d = disc();
    std::memset(g_mem, 0, kMemory);
    g_mem[d.owned + 2] = 1;
    g_mem[d.owned + 5] = 1;
    g_mem[d.slot + 2] = 10;
    g_mem[d.slot + 5] = 20;
    g_mem[d.slot + 7] = 11;
    put<std::uint16_t>(d.weapon_table + 10 * kRowSize + kRowMaxAmmo, 40);
    put<std::int16_t>(d.weapon_table + 10 * kRowSize + kRowNext, 12);
    put<std::uint16_t>(d.weapon_table + 11 * kRowSize + kRowMaxAmmo, 30);
    put<int32_t>(d.ammo + 2 * 4, 3);
    put<int32_t>(d.max_health, 8);
    put<int32_t>(d.hero + kHeroHealth, 4);
}

int ammo(int id) {
    return get<int32_t>(disc().ammo + 4u * static_cast<std::uint32_t>(id));
}

int health() {
    return get<int32_t>(disc().hero + kHeroHealth);
}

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
    CHECK(std::strcmp(info.id, "cheats") == 0 && std::strcmp(info.version, "0.5.5") == 0);
    g_mem = static_cast<std::uint8_t*>(std::calloc(1, kMemory));
    CHECK(g_mem != nullptr);
    g_handle = reinterpret_cast<openrac_mod*>(&info);
    g_play.size = sizeof g_play;
    g_play.phase = OPENRAC_PLAY_PLAYING;
    g_play.level = 3;
    g_play.loads = 1;

    // An unknown Going Commando disc: refused, naming it, before any hook.
    CHECK(!load_with("rac2", "jp") && g_failed.find("jp") != std::string::npos && g_hooks.empty());

    for (const char* version : {"ntsc", "pal", "ntsc2"}) {
        std::printf("--- disc %s\n", version);
        g_bools = {{"show_status", 1}};
        g_strings.clear();
        g_bolts = 0;
        g_damage_calls.clear();
        g_ammo_calls.clear();
        g_bolt_calls = 0;
        g_vendor_price_base = 42;
        g_vendor_price_calls = 0;
        g_hits.clear();
        g_given.clear();
        g_unlocked.clear();
        g_platinum_base = 7;
        g_speed_calls.clear();
        g_hero_update_calls = 0;
        g_simulate_jump = false;
        g_disc = version;
        lay_world();
        CHECK(load_with("rac2", version) && g_failed.empty());
        CHECK(g_hooks.size() == 10);
        CHECK(hook("rac2.player.take_damage") && hook("rac2.weapon.take_ammo")
              && hook("rac2.vendor.price") && hook("rac2.bolt.collect")
              && hook("rac2.combat.post_hit") && hook("rac2.item.give")
              && hook("rac2.planet.unlock") && hook("rac2.collectibles.platinum_count")
              && hook("rac2.player.approach_speed") && hook("rac2.player.update"));
        CHECK(g_pause_items.size() == 1 && g_pause_items[0] == "Cheats");
        CHECK(
            g_shown.labels.size() == 15 && g_shown.labels[2] == "Free vendor"
            && g_shown.labels[4] == "Weapon experience multiplier"
            && g_shown.labels[5] == "Damage multiplier"
            && g_shown.labels[6] == "Movement speed multiplier"
            && g_shown.labels[7] == "Jump height multiplier"
            && g_shown.labels[9] == "Refill health"
            && g_shown.labels[11] == "Give 50 platinum bolts"
            && g_shown.labels[12] == "Give every weapon and gadget"
            && g_shown.labels[14] == "Unlock every planet"
        );
        CHECK(g_menu.title == "Cheats" && g_menu.actions.size() == 15);

        auto damage = reinterpret_cast<DamageFn>(hook("rac2.player.take_damage"));
        auto take = reinterpret_cast<AmmoFn>(hook("rac2.weapon.take_ammo"));
        auto price = reinterpret_cast<VendorPriceFn>(hook("rac2.vendor.price"));
        auto bolt = reinterpret_cast<BoltFn>(hook("rac2.bolt.collect"));
        auto postHit = reinterpret_cast<PostHitFn>(hook("rac2.combat.post_hit"));
        auto give = reinterpret_cast<ItemGiveFn>(hook("rac2.item.give"));
        auto unlock = reinterpret_cast<PlanetUnlockFn>(hook("rac2.planet.unlock"));
        auto platinumTotal = reinterpret_cast<PlatinumFn>(hook("rac2.collectibles.platinum_count"));
        auto approachSpeed = reinterpret_cast<ApproachSpeedFn>(hook("rac2.player.approach_speed"));
        auto heroUpdate = reinterpret_cast<HeroUpdateFn>(hook("rac2.player.update"));

        // Every cheat off: the game's own calls.
        damage(2);
        CHECK(g_damage_calls.size() == 1 && g_damage_calls[0] == 2);
        CHECK(take(-1, 1) == 0 && g_ammo_calls.back() == std::make_pair(-1, 1));
        CHECK(price() == 42);
        bolt(0x100);
        CHECK(g_bolts == 5);
        put<float>(kRequestAddr + kHitDamage, 4.0f);
        postHit(99, kRequestAddr);
        CHECK(g_hits.back() == std::make_pair(static_cast<std::uint32_t>(99), 4.0f));
        CHECK(get<float>(kRequestAddr + kHitDamage) == 4.0f);
        CHECK(platinumTotal() == 7);
        put<float>(disc().hero + kHeroTargetSpeed, 4.0f);
        approachSpeed(1.0f, 2.0f);
        CHECK((g_speed_calls.back() == std::array<float, 3>{1.0f, 2.0f, 4.0f}));
        put<float>(disc().hero + kVerticalOffset, 0.0f);
        g_simulate_jump = true;
        heroUpdate();
        CHECK(get<float>(disc().hero + kVerticalOffset) == kJumpImpulse);  // unscaled, x1

        // Cross held: page events are the player's choices.
        pad_report(0);  // nothing held: the port's word holds, and buttons choose

        // Invincibility on from the page: a hit is not passed on, a heal still is.
        page_event(OPENRAC_UI_CHANGE, 0, 1);
        CHECK(g_shown.choices[0] == 1);
        damage(3);
        CHECK(g_damage_calls.size() == 1);
        damage(-1);
        CHECK(g_damage_calls.size() == 2);

        // Infinite ammo on: owned weapons filled to their version's max, shots take nothing.
        page_event(OPENRAC_UI_CHANGE, 1, 1);
        CHECK(ammo(2) == 40 && ammo(5) == 0 && ammo(7) == 0);
        CHECK(take(-1, 2) == 1 && g_ammo_calls.back() == std::make_pair(-1, 0));

        // Free vendor on from the page: every price 0; off again, the game's own.
        page_event(OPENRAC_UI_CHANGE, 2, 1);
        CHECK(g_shown.choices[2] == 1 && price() == 0);
        page_event(OPENRAC_UI_CHANGE, 2, 0);
        CHECK(price() == 42);

        // Bolts x10: a 5-bolt coin gives 50.
        page_event(OPENRAC_UI_CHANGE, 3, 4);
        CHECK(g_shown.choices[3] == 4);
        g_bolts = 0;
        bolt(0x100);
        CHECK(g_bolts == 50);

        // Weapon experience x5: a frame establishes item 2's baseline (its first tick seen, so
        // nothing to multiply yet), then a gain the game's own code would have made (here written
        // directly, as the game has no hook point for it) has the rest of the multiple added at
        // the next frame. Item 7, not owned, is left alone.
        page_event(OPENRAC_UI_CHANGE, 4, 3);
        CHECK(g_shown.choices[4] == 3);
        g_frame(g_frame_user);
        put<int32_t>(disc().exp + 2 * 4, 10);
        put<int32_t>(disc().exp + 7 * 4, 10);
        g_frame(g_frame_user);
        CHECK(get<int32_t>(disc().exp + 2 * 4) == 50);
        CHECK(get<int32_t>(disc().exp + 7 * 4) == 10);

        // Damage x10 from the page: the request's damage is ten times while the game sees it, put
        // back after (the same request may be posted to another victim once this call returns).
        page_event(OPENRAC_UI_CHANGE, 5, 4);
        CHECK(g_shown.choices[5] == 4);
        put<float>(kRequestAddr + kHitDamage, 4.0f);
        postHit(7, kRequestAddr);
        CHECK(g_hits.back() == std::make_pair(static_cast<std::uint32_t>(7), 40.0f));
        CHECK(get<float>(kRequestAddr + kHitDamage) == 4.0f);

        // Movement speed x2 from the page: the target ground speed (freshly set here, as player
        // input would set it) is doubled before the game eases toward it, the easing's own rates
        // doubled too, so the ramp to the new speed takes as long relatively as it always does.
        page_event(OPENRAC_UI_CHANGE, 6, 3);
        CHECK(g_shown.choices[6] == 3);
        put<float>(disc().hero + kHeroTargetSpeed, 4.0f);
        approachSpeed(1.0f, 2.0f);
        CHECK((g_speed_calls.back() == std::array<float, 3>{2.0f, 4.0f, 8.0f}));

        // Jump height x3 from the page: a fresh jump's own rise (not his whole new velocity, in
        // case he was already moving some other way) is tripled, right as it happens.
        page_event(OPENRAC_UI_CHANGE, 7, 4);
        CHECK(g_shown.choices[7] == 4);
        put<float>(disc().hero + kVerticalOffset, 1.0f);  // already moving up a little, say a lift
        g_simulate_jump = true;
        heroUpdate();
        // before=1, the jump's own call sets it to kJumpImpulse=6, a rise of 5: 1 + 5*3 = 16.
        CHECK(get<float>(disc().hero + kVerticalOffset) == 1.0f + (kJumpImpulse - 1.0f) * 3.0f);

        // A normal tick's own gravity, not a jump, is left alone: far under kJumpThreshold.
        put<float>(disc().hero + kVerticalOffset, 5.0f);
        g_simulate_jump = false;
        heroUpdate();
        CHECK(get<float>(disc().hero + kVerticalOffset) == 5.0f - kGravityPull);

        // Refill ammo button.
        put<int32_t>(disc().ammo + 2 * 4, 1);
        page_event(OPENRAC_UI_CHOOSE, 8, 0);
        CHECK(ammo(2) == 40);

        // Refill health button; not in a vehicle; not when dead.
        page_event(OPENRAC_UI_CHOOSE, 9, 0);
        CHECK(health() == 8);
        put<int32_t>(disc().hero + kHeroHealth, 2);
        g_mem[disc().hero + kHeroVehicleMode] = 1;
        page_event(OPENRAC_UI_CHOOSE, 9, 0);
        CHECK(health() == 2);
        g_mem[disc().hero + kHeroVehicleMode] = 0;
        put<int32_t>(disc().hero + kHeroHealth, 0);
        page_event(OPENRAC_UI_CHOOSE, 9, 0);
        CHECK(health() == 0);

        // Give bolts button.
        g_bolts = 7;
        page_event(OPENRAC_UI_CHOOSE, 10, 0);
        CHECK(g_bolts == 10007);

        // Give platinum bolts button: added to PlatinumBolts_CountTotal's own total, not to the
        // regular bolts (this OpenRAC has the hook, so the fallback is not used).
        g_bolts = 3;
        page_event(OPENRAC_UI_CHOOSE, 11, 0);
        CHECK(g_bolts == 3 && platinumTotal() == 57);

        // Give every weapon and gadget button: the game's own giver, called for every item.
        page_event(OPENRAC_UI_CHOOSE, 12, 0);
        CHECK(g_given.size() == kItems);
        CHECK(g_given.front() == 0 && g_given.back() == static_cast<int32_t>(kItems) - 1);

        // Mega-upgrade every weapon button: item 2's row follows to its next (a Mega's), its
        // experience cleared; item 5 (a gadget, no next) and item 7 (not owned) untouched.
        put<int32_t>(disc().exp + 2 * 4, 999);
        page_event(OPENRAC_UI_CHOOSE, 13, 0);
        CHECK(get<std::uint8_t>(disc().slot + 2) == 12 && get<int32_t>(disc().exp + 2 * 4) == 0);
        CHECK(get<std::uint8_t>(disc().slot + 5) == 20 && get<std::uint8_t>(disc().slot + 7) == 11);

        // Unlock every planet button: item-randomizer's own level count (src/rac2/rando2.h's
        // R2_LEVEL_COUNT), 0 to one less.
        page_event(OPENRAC_UI_CHOOSE, 14, 0);
        CHECK(g_unlocked.size() == 31 && g_unlocked.front() == 0 && g_unlocked.back() == 30);

        // Outside a level the buttons, and the weapon exp multiplier, do nothing.
        g_level = -1;
        page_event(OPENRAC_UI_CHOOSE, 8, 0);
        put<int32_t>(disc().ammo + 2 * 4, 1);
        page_event(OPENRAC_UI_CHOOSE, 8, 0);
        CHECK(ammo(2) == 1);
        put<int32_t>(disc().exp + 2 * 4, 60);
        g_frame(g_frame_user);
        CHECK(get<int32_t>(disc().exp + 2 * 4) == 60);
        g_given.clear();
        page_event(OPENRAC_UI_CHOOSE, 12, 0);
        CHECK(g_given.empty());
        g_level = 3;

        // The HUD line after a frame: with this many cheats on, past the fixed 64-byte buffer
        // (openrac_hud_text.text), cut back to the last whole cheat it names and marked, not a
        // word cut in half.
        g_frame(g_frame_user);
        CHECK(g_hud_text.find("x10") != std::string::npos);
        CHECK(g_hud_text.size() <= 63 && g_hud_text.substr(g_hud_text.size() - 3) == "...");
        std::printf("HUD: %s\n", g_hud_text.c_str());

        // The overlay menu switches invincibility back off; refill health from it.
        flip(1, 0);
        g_boundary(g_boundary_user, 0);
        damage(3);
        CHECK(g_damage_calls.back() == 3);
        put<int32_t>(disc().hero + kHeroHealth, 3);
        press(10);
        CHECK(health() == 8);

        // Give platinum bolts from the overlay; nothing outside a level.
        press(12);
        CHECK(platinumTotal() == 107);
        g_level = -1;
        press(12);
        CHECK(platinumTotal() == 107);
        g_level = 3;
    }

    // From the launcher's settings: on from the start.
    g_bools = {{"invincible", 1}, {"infinite_ammo", 1}, {"free_vendor", 1}};
    g_strings = {
        {"bolt_multiplier", "3"},
        {"weapon_exp_multiplier", "2"},
        {"damage_multiplier", "2"},
        {"move_speed_multiplier", "1.5"},
        {"jump_multiplier", "3"},
    };
    g_damage_calls.clear();
    g_vendor_price_base = 42;
    lay_world();
    CHECK(load_with("rac2", "ntsc2"));
    reinterpret_cast<DamageFn>(hook("rac2.player.take_damage"))(4);
    CHECK(g_damage_calls.empty());
    CHECK(reinterpret_cast<VendorPriceFn>(hook("rac2.vendor.price"))() == 0);
    g_bolts = 0;
    reinterpret_cast<BoltFn>(hook("rac2.bolt.collect"))(0x100);
    CHECK(g_bolts == 15);

    // The weapon experience and damage multipliers are on from the start too.
    g_frame(g_frame_user);
    put<int32_t>(disc().exp + 2 * 4, 10);
    g_frame(g_frame_user);
    CHECK(get<int32_t>(disc().exp + 2 * 4) == 20);
    put<float>(kRequestAddr + kHitDamage, 4.0f);
    reinterpret_cast<PostHitFn>(hook("rac2.combat.post_hit"))(1, kRequestAddr);
    CHECK(g_hits.back() == std::make_pair(static_cast<std::uint32_t>(1), 8.0f));

    // The movement speed multiplier is on from the start too.
    put<float>(disc().hero + kHeroTargetSpeed, 4.0f);
    g_speed_calls.clear();
    reinterpret_cast<ApproachSpeedFn>(hook("rac2.player.approach_speed"))(1.0f, 2.0f);
    CHECK((g_speed_calls.back() == std::array<float, 3>{1.5f, 3.0f, 6.0f}));

    // The jump height multiplier is on from the start too.
    put<float>(disc().hero + kVerticalOffset, 0.0f);
    g_simulate_jump = true;
    reinterpret_cast<HeroUpdateFn>(hook("rac2.player.update"))();
    CHECK(get<float>(disc().hero + kVerticalOffset) == kJumpImpulse * 3.0f);

    // No room in the pause menu: still loads.
    g_refuse_pause = true;
    CHECK(load_with("rac2", "ntsc2") && g_failed.empty() && g_pages.size() == 1);
    g_refuse_pause = false;

    std::printf("cheats rac2 load test: ok\n");
    return 0;
}
