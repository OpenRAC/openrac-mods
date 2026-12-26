// SPDX-License-Identifier: GPL-3.0-or-later
// The save states mod's library as the port loads it, against a host table made here: a save and a
// load through the keys and through the menu, a load from another level and from the title, a save
// refused outside play, an empty slot, a state of another run, and one the port refuses.
//
// Run with the library's path: save_states_load_test <save-states.dylib|.so|.dll>.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <map>
#include <string>
#include <thread>
#include <vector>

#include "openrac/keys.h"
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
            std::fprintf(                                                                          \
                stderr, "%s:%d: %s (notice: %s)\n", __FILE__, __LINE__, #c, g_notice.c_str()       \
            );                                                                                     \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (0)

namespace {

// The host's game: some memory, a phase and a level.
std::vector<std::uint8_t> g_game(200000, 1);
openrac_play_status g_play{};
bool g_refuse;
int g_started = -1;
int g_travelled = -1;
std::string g_folder;

std::string g_notice;
std::string g_failed;
openrac_input g_input{};
std::deque<std::uint32_t> g_actions;
std::vector<std::string> g_slots;
std::uint32_t g_slot;
std::uint32_t g_format = 7;
std::map<std::uint32_t, std::string> g_values;
std::map<std::uint32_t, std::uint32_t> g_flags;
openrac_tick_boundary_fn g_boundary;
void* g_boundary_user;

void host_log(openrac_mod*, int, const char*) {}

void host_fail(openrac_mod*, const char* reason) {
    g_failed = reason;
}

const char* host_setting_string(openrac_mod*, const char* key) {
    const std::string name = key;

    return name == "key_save"       ? "Home"
           : name == "key_load"     ? "End"
           : name == "key_previous" ? "PageUp"
                                    : "PageDown";
}

const openrac_input* host_input() {
    return &g_input;
}

int host_on_tick_boundary(openrac_mod*, openrac_tick_boundary_fn fn, void* user) {
    g_boundary = fn;
    g_boundary_user = user;
    return OPENRAC_HOOK_OK;
}

std::size_t host_size() {
    return g_game.size();
}

int host_save(void* out, std::size_t size) {
    // Not at this tick.
    if (g_refuse) {
        return -1;
    }

    CHECK(size == g_game.size());
    std::memcpy(out, g_game.data(), size);
    return 0;
}

int host_load(const void* data, std::size_t size) {
    CHECK(size == g_game.size());

    if (g_refuse) {
        return -1;
    }

    std::memcpy(g_game.data(), data, size);
    return 0;
}

int host_play_status(openrac_play_status* out) {
    *out = g_play;
    return OPENRAC_HOOK_OK;
}

const char* host_level_name(int level) {
    return level == 1 ? "Oozla" : level == 2 ? "Maktar" : nullptr;
}

int host_play_start(openrac_mod*, int level, const void* save, std::size_t) {
    CHECK(save == nullptr);
    g_started = level;
    return OPENRAC_HOOK_OK;
}

int host_play_travel(openrac_mod*, int level) {
    g_travelled = level;
    return OPENRAC_HOOK_OK;
}

int host_play_notice(openrac_mod*, const char* text) {
    g_notice = text;
    return OPENRAC_HOOK_OK;
}

int host_menu(openrac_mod*, const char*, const openrac_developer_menu_item*, std::uint32_t count) {
    CHECK(count == 14);
    return OPENRAC_HOOK_OK;
}

std::uint32_t host_take_action(openrac_mod*) {
    if (g_actions.empty()) {
        return 0;
    }

    const std::uint32_t action = g_actions.front();

    g_actions.pop_front();
    return action;
}

int host_choice(
    openrac_mod*, std::uint32_t, const char* const* values, std::uint32_t count, std::uint32_t index
) {
    g_slots.assign(values, values + count);
    g_slot = index;
    return OPENRAC_HOOK_OK;
}

int host_value(openrac_mod*, std::uint32_t) {
    return static_cast<int>(g_slot);
}

std::uint32_t host_format() {
    return g_format;
}

int host_look(openrac_mod*, std::uint32_t action, const openrac_developer_menu_look* look) {
    g_values[action] = look->value != nullptr ? look->value : "";
    g_flags[action] = look->flags;
    return OPENRAC_HOOK_OK;
}

int host_label(openrac_mod*, std::uint32_t, const char*) {
    return OPENRAC_HOOK_OK;
}

const char* host_data_dir(openrac_mod*) {
    return g_folder.c_str();
}

void tick(int count = 1) {
    // Each tick: a new input, then the boundary.
    for (int i = 0; i < count; ++i) {
        ++g_input.tick;
        g_boundary(g_boundary_user, g_input.tick);
        std::memset(g_input.keys, 0, sizeof g_input.keys);
    }
}

void press(const char* key) {
    g_input.keys[openrac_bind_from_name(key)] = OPENRAC_KEY_HELD | OPENRAC_KEY_PRESSED;
    tick();
}

}  // namespace

int main(int argc, char** argv) {
    CHECK(argc == 2);
    g_folder = "save-states-load-test";
    std::filesystem::remove_all(g_folder);

    openrac_api api{};
    api.api_major = OPENRAC_MOD_API_MAJOR;
    api.api_minor = OPENRAC_MOD_API_MINOR;
    api.size = sizeof api;
    api.game = "rac2";
    api.version = "ntsc";
    api.log = host_log;
    api.fail = host_fail;
    api.setting_string = host_setting_string;
    api.input = host_input;
    api.on_tick_boundary = host_on_tick_boundary;
    api.savestate_size = host_size;
    api.savestate_format = host_format;
    api.developer_menu_look = host_look;
    api.developer_menu_set_label = host_label;
    api.savestate_save = host_save;
    api.savestate_load = host_load;
    api.play_status = host_play_status;
    api.level_name = host_level_name;
    api.play_start = host_play_start;
    api.play_travel = host_play_travel;
    api.play_notice = host_play_notice;
    api.developer_menu = host_menu;
    api.take_developer_menu_action = host_take_action;
    api.developer_menu_choice = host_choice;
    api.developer_menu_value = host_value;
    api.data_dir = host_data_dir;

    void* library = open_library(argv[1]);
    CHECK(library != nullptr);

    using LoadFn = int (*)(const openrac_api*, openrac_mod*);
    const auto load = reinterpret_cast<LoadFn>(symbol(library, "openrac_mod_load"));
    CHECK(load != nullptr);

    g_input.size = sizeof g_input;
    g_input.focused = 1;
    g_play.size = sizeof g_play;
    g_play.phase = OPENRAC_PLAY_PLAYING;
    g_play.level = 1;
    CHECK(load(&api, reinterpret_cast<openrac_mod*>(&api)) == 0);
    CHECK(g_failed.empty() && g_boundary != nullptr);
    CHECK(g_slots.size() == 10 && g_slots[0] == "1: empty");

    // Nothing in the slot yet.
    press("End");
    CHECK(g_notice.find("empty") != std::string::npos);

    // Not from a menu.
    g_play.phase = OPENRAC_PLAY_MENU;
    press("Home");
    CHECK(g_notice.find("only while you play") != std::string::npos);
    g_play.phase = OPENRAC_PLAY_PLAYING;

    // Refused for some ticks, then not; and for good.
    g_refuse = true;
    press("Home");
    tick(100);
    CHECK(g_notice.find("can't be saved") != std::string::npos);
    press("Home");
    tick(10);
    g_refuse = false;
    tick();

    // Saved, changed, back: from the pause menu too.
    CHECK(g_notice == "Slot 1 saved");
    CHECK(g_slots[0].rfind("1: Oozla, ", 0) == 0);
    g_game.assign(g_game.size(), 9);
    g_play.phase = OPENRAC_PLAY_MENU;
    press("End");
    CHECK(g_notice == "Slot 1 loaded" && g_game[0] == 1 && g_game.back() == 1);
    g_play.phase = OPENRAC_PLAY_PLAYING;

    // The line goes away.
    tick(200);
    CHECK(g_notice.empty());

    // The slot before the first is the last; the menu's rows do what the keys do.
    press("PageUp");
    CHECK(g_slot == 9 && g_notice == "Slot 10: empty");
    g_slot = 1;
    g_actions = {3, 1};
    g_play.level = 2;
    g_game.assign(g_game.size(), 2);
    tick();
    CHECK(g_notice == "Slot 2 saved" && g_slots[1].rfind("2: Maktar, ", 0) == 0);

    // A state of another level: there first.
    g_slot = 0;
    g_actions = {3, 2};
    tick();
    CHECK(g_travelled == 1 && g_notice == "Going to Oozla" && g_game[0] == 2);
    g_play.phase = OPENRAC_PLAY_LOADING;
    tick(5);
    g_play.phase = OPENRAC_PLAY_PLAYING;
    g_play.level = 1;
    // Refused for some ticks, then not.
    g_refuse = true;
    tick(10);
    CHECK(g_game[0] == 2);
    g_refuse = false;
    tick();
    CHECK(g_notice == "Slot 1 loaded" && g_game[0] == 1);

    // From the title, in a new game.
    g_play.phase = OPENRAC_PLAY_FRONT_END;
    g_play.level = -1;
    press("End");
    CHECK(g_started == 1);
    g_play.phase = OPENRAC_PLAY_PLAYING;
    g_play.level = 1;
    tick();
    CHECK(g_notice == "Slot 1 loaded");

    // Refused for good: it stops, and the keys work again.
    g_refuse = true;
    press("End");
    tick(200);
    g_refuse = false;
    press("PageDown");
    CHECK(g_slot == 1);

    // The files are there for the next run: loaded again, the slots are as they were.
    CHECK(std::filesystem::exists(g_folder + "/rac2-ntsc/slot-1.state"));
    CHECK(std::filesystem::exists(g_folder + "/rac2-ntsc/slot-2.state"));
    g_slots.clear();
    CHECK(load(&api, reinterpret_cast<openrac_mod*>(&api)) == 0);
    CHECK(g_slots[0].rfind("1: Oozla, ", 0) == 0 && g_slots[2] == "3: empty");

    CHECK((g_flags[10] & OPENRAC_DEVELOPER_MENU_LOCKED) == 0 && g_values[12] == "Empty");

    // After an update whose snapshots are of another kind: the menu says so, and nothing loads.
    g_format = 8;
    CHECK(load(&api, reinterpret_cast<openrac_mod*>(&api)) == 0);
    CHECK(g_slots[0] == "1: Oozla, old version");
    CHECK((g_flags[10] & OPENRAC_DEVELOPER_MENU_LOCKED) != 0);
    CHECK(g_values[10].find("another version") != std::string::npos);
    g_game[0] = 77;
    g_slot = 0;
    g_actions = {3, 2};
    tick();
    CHECK(g_notice.find("another OpenRAC version") != std::string::npos && g_game[0] == 77);

    std::filesystem::remove_all(g_folder);
    return 0;
}
