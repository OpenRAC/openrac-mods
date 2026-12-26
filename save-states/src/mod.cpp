// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Save states (README.md): the whole game kept in a slot at any moment of play, and brought back.
// The port makes and restores the snapshot (openrac_api.savestate_save); this mod has the slots,
// their files, the keys and the menu, and brings the game to a state's level first. Nothing here
// is of one game, so every game the port has snapshots for shares it.
#include "openrac/mod.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <vector>

#include "load_flow.h"
#include "openrac/keys.h"
#include "state_file.h"

namespace {

using states::LoadFlow;
using states::StateInfo;

constexpr int kSlots = 10;

// What the menu says of a state this OpenRAC version cannot load, and of all of them.
constexpr const char* k_too_old = "From another version, can't load";
constexpr const char* k_warning =
    "An OpenRAC update can make old states stop working. Keep saving in the game too.";

// How long the port may refuse a save (a memory card at work, a frame that took two ticks), in ticks.
constexpr int kSaveTicks = 60;

// How long a line at the top of the picture stays, in ticks.
constexpr int kNoticeTicks = 150;

// The rows of the mod's tab in OpenRAC's menu.
enum Action : std::uint32_t {
    ACTION_SAVE = 1,
    ACTION_LOAD = 2,
    ACTION_SLOT = 3,
    ACTION_WARNING = 4,
    ACTION_LIST = 10,  // The first slot's row; the others follow.
};

openrac::Mod* s_mod;
std::filesystem::path s_folder;
// The kind of snapshot this OpenRAC version makes and loads.
std::uint32_t s_format;

// The keys, as binds of openrac/keys.h.
int s_key_save;
int s_key_load;
int s_key_previous;
int s_key_next;

// The slot in use, from 0, and what each slot's state is of (no level: an empty slot).
int s_slot;
std::array<StateInfo, kSlots> s_infos;

// The line shown now, as ticks left.
int s_notice_left;

// The input's tick the keys were last read at: a boundary without a new one reads none twice.
std::uint32_t s_input_tick;

// The state's bytes: written out by s_writing while it runs, read into for a load.
std::vector<std::uint8_t> s_raw;
std::future<std::string> s_writing;
int s_writing_slot;

// The ticks a save may still be tried; 0 when none is on its way.
int s_save_ticks;

// The load on its way, if any, and what its state is of.
std::unique_ptr<LoadFlow> s_load;
StateInfo s_load_info;

// Shows `text` at the top of the picture for a while, and logs it.
void notice(const std::string& text) {
    s_mod->play_notice(text);
    s_mod->info(text);
    s_notice_left = kNoticeTicks;
}

std::string slot_name(int slot) {
    return "Slot " + std::to_string(slot + 1);
}

std::filesystem::path slot_file(int slot) {
    return s_folder / ("slot-" + std::to_string(slot + 1) + ".state");
}

// Returns whether the state of a slot is one this OpenRAC version can load.
bool fits(const StateInfo& info) {
    return info.format == s_format;
}

// Returns when a state was saved, in the player's own time: "26 Dec 14:05".
std::string slot_time(const StateInfo& info) {
    char when[32] = "";
    const std::time_t time = static_cast<std::time_t>(info.time);

    // A time the system knows.
    if (const std::tm* local = std::localtime(&time)) {
        std::strftime(when, sizeof when, "%d %b %H:%M", local);
    }

    return when;
}

// Returns what a slot holds, for the menu's row and the line in the game: "3: Oozla, 26 Dec 14:05".
std::string slot_label(int slot) {
    const StateInfo& info = s_infos[static_cast<std::size_t>(slot)];
    const std::string number = std::to_string(slot + 1) + ": ";

    // Nothing saved.
    if (info.level < 0) {
        return number + "empty";
    }

    return number + info.planet + ", " + (fits(info) ? slot_time(info) : "old version");
}

// Returns a slot's name on the list: "Slot 3: Oozla".
std::string slot_row(int slot) {
    const StateInfo& info = s_infos[static_cast<std::size_t>(slot)];

    return slot_name(slot) + (info.level < 0 ? "" : ": " + info.planet);
}

// Puts the slots on the menu: the one in use on its row, and each on the list.
void show_slots() {
    std::array<std::string, kSlots> labels;
    std::array<const char*, kSlots> values{};

    // Each slot.
    for (int slot = 0; slot < kSlots; ++slot) {
        const auto at = static_cast<std::size_t>(slot);
        const StateInfo& info = s_infos[at];
        const bool empty = info.level < 0;
        const std::string value = empty ? "Empty" : fits(info) ? slot_time(info) : k_too_old;
        const std::uint32_t action = ACTION_LIST + static_cast<std::uint32_t>(slot);

        labels[at] = slot_label(slot);
        values[at] = labels[at].c_str();
        s_mod->developer_menu_set_label(action, slot_row(slot).c_str());
        // One that cannot be loaded is dim.
        s_mod->menu_look(
            action,
            OPENRAC_DEVELOPER_MENU_INFO
                | (empty || !fits(info) ? OPENRAC_DEVELOPER_MENU_LOCKED : 0u),
            value.c_str()
        );
    }

    s_mod->menu_choice(ACTION_SLOT, values.data(), kSlots, static_cast<std::uint32_t>(s_slot));
}

// Takes `slot` in use.
void choose_slot(int slot) {
    s_slot = (slot + kSlots) % kSlots;
    show_slots();
}

// Ends the write on its way, if any: waits for it, or only looks when not `wait`.
void finish_writing(bool wait) {
    // None, or not done yet.
    if (!s_writing.valid()
        || (!wait && s_writing.wait_for(std::chrono::seconds(0)) != std::future_status::ready)) {
        return;
    }

    const std::string error = s_writing.get();

    // The file is what it was before, whatever that is.
    if (!error.empty()) {
        StateInfo& info = s_infos[static_cast<std::size_t>(s_writing_slot)];

        // No state there before either.
        if (!states::read_info(slot_file(s_writing_slot), info)) {
            info = StateInfo{};
        }

        show_slots();
        notice(slot_name(s_writing_slot) + " not saved: " + error);
    }
}

// Saves the game into the slot in use, or tries again at the next tick when the port says no.
void step_save() {
    // None on its way.
    if (s_save_ticks == 0) {
        return;
    }

    --s_save_ticks;

    const openrac_play_status status = s_mod->play_status();

    // Only with the player in control: a menu, a scene or a loading level cannot be gone back to.
    if (status.phase != OPENRAC_PLAY_PLAYING) {
        s_save_ticks = 0;
        notice("You can save a state only while you play");
        return;
    }

    finish_writing(true);

    const std::size_t size = s_mod->savestate_size();

    // The port has none for this game.
    if (size == 0) {
        s_save_ticks = 0;
        notice("This OpenRAC version has no save states for this game");
        return;
    }

    s_raw.resize(size);

    // The port says no at this moment.
    try {
        s_mod->savestate_save(s_raw.data(), size);
    } catch (const openrac::Error&) {
        // Its last try.
        if (s_save_ticks == 0) {
            notice("The game can't be saved at this moment, try again");
        }

        return;
    }

    s_save_ticks = 0;

    StateInfo info;
    info.game = std::string(s_mod->game());
    info.disc = std::string(s_mod->version());
    info.planet = s_mod->level_name(status.level);
    info.level = status.level;
    info.time = static_cast<std::int64_t>(std::time(nullptr));
    info.format = s_format;

    // A level with no name.
    if (info.planet.empty()) {
        info.planet = "Level " + std::to_string(status.level);
    }

    s_infos[static_cast<std::size_t>(s_slot)] = info;
    s_writing_slot = s_slot;
    // The game goes on while the file is written; nothing touches s_raw until finish_writing().
    s_writing = std::async(std::launch::async, [file = slot_file(s_slot), info] {
        return states::write_state(file, info, s_raw);
    });
    show_slots();
    notice(slot_name(s_slot) + " saved");
}

// Starts a load of the slot in use.
void load() {
    finish_writing(true);

    const std::string error = states::read_state(slot_file(s_slot), s_load_info, s_raw);

    // No state, or a damaged one.
    if (!error.empty()) {
        notice(slot_name(s_slot) + " not loaded: " + error);
        return;
    }

    // One the port would refuse: said now, not after a flight.
    if (s_load_info.format != s_format || s_raw.size() != s_mod->savestate_size()) {
        notice(slot_name(s_slot) + " is from another OpenRAC version and can't be loaded");
        return;
    }

    s_load = std::make_unique<LoadFlow>(s_load_info.level);
}

// Moves the load on its way on by a tick.
void step_load() {
    // None.
    if (!s_load) {
        return;
    }

    // What this tick asks for.
    switch (s_load->next(s_mod->play_status())) {
        case LoadFlow::Step::Wait:
            break;
        case LoadFlow::Step::Load:
            try {
                s_mod->savestate_load(s_raw.data(), s_raw.size());
            } catch (const openrac::Error&) {
                s_load->refused();
                break;
            }

            s_load.reset();
            notice(slot_name(s_slot) + " loaded");
            break;
        case LoadFlow::Step::Start:
            // Asked again at the next tick when refused.
            if (s_mod->play_start(s_load->level()) != OPENRAC_HOOK_OK) {
                s_load->not_moved();
                break;
            }

            notice("Going to " + s_load_info.planet);
            break;
        case LoadFlow::Step::Travel:
            // Asked again at the next tick when refused.
            if (s_mod->play_travel(s_load->level()) != OPENRAC_HOOK_OK) {
                s_load->not_moved();
                break;
            }

            notice("Going to " + s_load_info.planet);
            break;
        case LoadFlow::Step::Skip:
            s_mod->play_skip();
            break;
        case LoadFlow::Step::GiveUp:
            s_load.reset();
            notice(slot_name(s_slot) + " can't be loaded here");
            break;
    }
}

// Does what the player chose in the menu since the last tick.
void read_menu() {
    // Each press, oldest first.
    while (const std::uint32_t action = s_mod->take_developer_menu_action()) {
        // Which row.
        switch (action) {
            case ACTION_SAVE:
                s_save_ticks = kSaveTicks;
                break;
            case ACTION_LOAD:
                load();
                break;
            case ACTION_SLOT:
                choose_slot(s_mod->menu_value(ACTION_SLOT));
                break;
            default:
                break;
        }
    }
}

// Does what the keys say.
void read_keys() {
    const openrac::Input input = s_mod->input();

    // Read already, or not the game's keys now.
    if (input.tick() == s_input_tick || !input.focused() || input.overlay()) {
        return;
    }

    s_input_tick = input.tick();

    // The slot before.
    if (input.pressed(s_key_previous)) {
        choose_slot(s_slot - 1);
        notice("Slot " + slot_label(s_slot));
    }

    // The slot after.
    if (input.pressed(s_key_next)) {
        choose_slot(s_slot + 1);
        notice("Slot " + slot_label(s_slot));
    }

    // Save.
    if (input.pressed(s_key_save)) {
        s_save_ticks = kSaveTicks;
    }

    // Load.
    if (input.pressed(s_key_load)) {
        load();
    }
}

// The port's tick boundary, the only place a state is saved or loaded.
void on_tick(std::uint32_t) {
    finish_writing(false);

    // The line has been up long enough.
    if (s_notice_left > 0 && --s_notice_left == 0) {
        s_mod->play_notice("");
    }

    // A load on its way: the player's choices wait for its end.
    if (s_load) {
        step_load();
        return;
    }

    // Nor do they change the slot while a save waits.
    if (s_save_ticks == 0) {
        read_menu();
        read_keys();
    }

    step_save();
    step_load();
}

int bind(const char* key) {
    return openrac_bind_from_name(s_mod->setting<std::string>(key).c_str());
}

void load_mod(openrac::Mod& mod) {
    s_mod = &mod;
    s_format = mod.savestate_format();
    s_key_save = bind("key_save");
    s_key_load = bind("key_load");
    s_key_previous = bind("key_previous");
    s_key_next = bind("key_next");

    const std::string folder = mod.data_dir();

    // Nowhere to keep them.
    if (folder.empty()) {
        throw openrac::Error("no folder to keep the states in");
    }

    s_folder = std::filesystem::u8path(folder)
               / (std::string(mod.game()) + "-" + std::string(mod.version()));

    // What each slot holds from before.
    for (int slot = 0; slot < kSlots; ++slot) {
        StateInfo& info = s_infos[static_cast<std::size_t>(slot)];

        // No state there.
        if (!states::read_info(slot_file(slot), info)) {
            info = StateInfo{};
        }
    }

    const std::string key_save = mod.setting<std::string>("key_save");
    const std::string key_load = mod.setting<std::string>("key_load");
    std::vector<openrac_developer_menu_item> items = {
        {"Slot", nullptr, ACTION_SLOT, "Slot in use"},
        {"Save state", key_save.c_str(), ACTION_SAVE, "Slot in use"},
        {"Load state", key_load.c_str(), ACTION_LOAD, "Slot in use"},
        {k_warning, nullptr, ACTION_WARNING, "Slot in use"},
    };

    std::array<std::string, kSlots> rows;

    // A row for each slot; a label can change only once the game runs, so it is right from here.
    for (std::uint32_t slot = 0; slot < kSlots; ++slot) {
        rows[slot] = slot_row(static_cast<int>(slot));
        items.push_back({rows[slot].c_str(), nullptr, ACTION_LIST + slot, "All slots"});
    }

    // The keys still work without the tab.
    if (!mod.developer_menu(
            "Save states", items.data(), static_cast<std::uint32_t>(items.size())
        )) {
        mod.warn("no tab in OpenRAC's menu: only the keys save and load");
    }

    mod.menu_look(ACTION_WARNING, OPENRAC_DEVELOPER_MENU_INFO, "");
    show_slots();
    mod.on_tick_boundary(on_tick);
}

}  // namespace

OPENRAC_MOD_CPP("save-states", "0.1.0", load_mod)
