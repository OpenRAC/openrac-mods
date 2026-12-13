// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Ratchet & Clank: Going Commando: the cheats mod's rac2 part (README.md; src/mod.cpp loads it for
// rac2, on the USA v1.01, PAL and USA v2.00 discs). Each cheat is applied where the game takes the
// value, through a hook point; with every cheat off each hook calls the game's own function as it
// was called, and nothing is written.
//
//   invincibility     rac2.player.take_damage: a hit is not passed on to the game
//   infinite ammo     rac2.weapon.take_ammo: the shot is allowed and takes no rounds
//   bolt multiplier   rac2.bolt.collect: after the game counts a bolt coin, the rest of the
//                     multiple is added (openrac_api.bolts)
//   weapon exp        no hook point (the game adds it directly, not through a call): each frame,
//   multiplier        a weapon's raw experience (discs.h's exp) is read against the tick before;
//                     a gain has the rest of the multiple added the same way the bolt multiplier
//                     does, so the game's own level-up check (which reads the same value) steps a
//                     weapon up sooner
//
// Buttons: refill every owned weapon's ammo to its max (the weapon table's, so it follows the
// difficulty mod), fill Ratchet's health to his max, a gift of bolts, and a gift of platinum
// bolts (Going Commando, and this mod, have no platinum bolts of their own; the button adds
// regular bolts, as the bolts gift does). Going Commando has no oxygen to run out of, so that
// cheat is Ratchet & Clank's only.
#include "game.h"

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "cheats.h"
#include "discs.h"
#include "openrac/games/rac2.hpp"
#include "pad_intent.h"

namespace {

using openrac::gaddr;
using namespace cheats::rac2;

constexpr uint32_t kWord = 4u;

// The pause page's rows, in order.
enum Row : int {
    ROW_INVINCIBLE = 0,
    ROW_AMMO = 1,
    ROW_BOLTS = 2,
    ROW_EXP = 3,
    ROW_REFILL = 4,
    ROW_HEALTH = 5,
    ROW_GIFT = 6,
    ROW_PLATINUM = 7,
};

// Where the HUD's line sits: the bottom of the game's 4:3 screen, centred, in the small font.
constexpr float kStatusX = 0.5f;
constexpr float kStatusY = 0.94f;
constexpr float kStatusScale = 1.0f;

openrac::Mod* s_mod;
const Disc* s_disc;
cheats::State s_state;
bool s_show_status;
bool s_trace;

// The weapon experience multiplier (one of cheats::k_multipliers): Going Commando only, so kept
// here rather than in the shared cheats::State.
int s_weapon_exp_multiplier = 1;

// Each item's raw experience at the tick before, so a gain can be multiplied; s_exp_seen is false
// until the first tick an item is read, so the weapon's experience from before the mod loaded, or
// from a multiplier switched on, is never itself multiplied.
std::array<int32_t, kItems> s_last_exp{};
std::array<bool, kItems> s_exp_seen{};

openrac::UiPage s_page;
bool s_has_page;

std::string s_shown;
uint32_t s_shown_loads;
bool s_shown_once;

cheats::Intent s_intent = cheats::Intent::Unknown;

void trace(const std::string& text) {
    if (s_trace) {
        s_mod->info(text);
    }
}

// Whether a level is loaded and playing: the refills and the gift need one.
bool in_level() {
    if (s_mod->loaded_level() < 0) {
        return false;
    }

    if (!s_mod->has_play()) {
        return true;
    }

    const openrac_play_status status = s_mod->play_status();
    return status.level >= 0 && status.phase != OPENRAC_PLAY_LOADING
           && status.phase != OPENRAC_PLAY_FRONT_END;
}

// Fills every owned weapon's ammo to its current version's max. Returns how many it filled.
int refill_ammo() {
    if (!in_level()) {
        return 0;
    }

    const openrac::Memory memory = s_mod->memory();
    const gaddr ammo = s_mod->relocate(s_disc->ammo);
    const gaddr owned = s_mod->relocate(s_disc->owned);
    const gaddr slots = s_mod->relocate(s_disc->slot);
    const gaddr table = s_mod->relocate_level(0, s_disc->weapon_table);

    if (ammo == 0 || owned == 0 || slots == 0 || table == 0) {
        return 0;
    }

    int filled = 0;

    for (uint32_t id = 0; id < kItems; ++id) {
        // Not owned.
        if (memory.read<uint8_t>(owned + id) == 0) {
            continue;
        }

        const uint32_t row = memory.read<uint8_t>(slots + id);

        // No record (a gadget or an item with no version).
        if (row >= kRows) {
            continue;
        }

        const int32_t max = memory.read<uint16_t>(table + row * kRowSize + kRowMaxAmmo);
        const gaddr slot = ammo + id * kWord;

        // No ammo to fill (a gadget), or full already.
        if (max <= 0 || memory.read<int32_t>(slot) >= max) {
            continue;
        }

        memory.write<int32_t>(slot, max);
        ++filled;
    }

    trace("refilled " + std::to_string(filled) + " weapons");
    return filled;
}

// Fills Ratchet's health to his max (not in a vehicle, where the game keeps its own limit).
void refill_health() {
    if (!in_level()) {
        return;
    }

    const openrac::Memory memory = s_mod->memory();
    const gaddr hero = s_mod->relocate(s_disc->hero);

    if (hero == 0 || memory.read<uint8_t>(hero + kHeroVehicleMode) == 1) {
        return;
    }

    const int32_t max = memory.read<int32_t>(s_mod->relocate(s_disc->max_health));
    const gaddr health = hero + kHeroHealth;
    const int32_t now = memory.read<int32_t>(health);

    // A max that makes sense, more than he has, and he is alive (a death is the game's to finish).
    if (max > 0 && max < 1000 && now > 0 && now < max) {
        memory.write<int32_t>(health, max);
    }

    trace("health " + std::to_string(now) + " -> " + std::to_string(max));
}

void give_bolts() {
    const int32_t add = cheats::gift_bolts(cheats::k_bolt_gift, s_mod->bolts(0));

    if (add > 0) {
        s_mod->bolts(add);
    }

    trace("gave " + std::to_string(add) + " bolts");
}

// Going Commando (and this mod) has no platinum bolts of its own: the button adds this many
// regular bolts, the same way the bolts gift does.
constexpr int32_t kPlatinumBoltGift = 50;

void give_platinum_bolts() {
    const int32_t add = cheats::gift_bolts(kPlatinumBoltGift, s_mod->bolts(0));

    if (add > 0) {
        s_mod->bolts(add);
    }

    trace("gave " + std::to_string(add) + " platinum bolts");
}

// Returns the extra to add to a gain of `gained` so it counts `multiplier` times, without taking
// `have` (the raw value after the gain) past INT32_MAX; 0 when there is nothing to add. The same
// math as the bolt multiplier's (cheats::extra_bolts), for the experience table's raw units.
int32_t extra_for_multiplier(int32_t gained, int multiplier, int32_t have) {
    if (gained <= 0 || multiplier <= 1) {
        return 0;
    }

    const int64_t extra = static_cast<int64_t>(gained) * (multiplier - 1);
    const int64_t room = static_cast<int64_t>(std::numeric_limits<int32_t>::max()) - have;

    if (room <= 0) {
        return 0;
    }

    return static_cast<int32_t>(extra < room ? extra : room);
}

// Each owned weapon's experience that grew since the tick before has the rest of the multiple
// added, so the game's own level-up check (which reads the same raw value) steps it up sooner. The
// baseline follows every tick, in or out of a level, so a change outside one (the pause menu, a
// vendor) is never read as a level's gain and multiplied once a level is back.
void apply_exp_multiplier() {
    if (s_weapon_exp_multiplier <= 1) {
        return;
    }

    const openrac::Memory memory = s_mod->memory();
    const gaddr exp = s_mod->relocate(s_disc->exp);
    const gaddr owned = s_mod->relocate(s_disc->owned);

    if (exp == 0 || owned == 0) {
        return;
    }

    const bool live = in_level();

    for (uint32_t id = 0; id < kItems; ++id) {
        // Not owned: nothing of its experience to multiply.
        if (memory.read<uint8_t>(owned + id) == 0) {
            continue;
        }

        const gaddr at = exp + id * kWord;
        const int32_t now = memory.read<int32_t>(at);

        // The first tick this item is seen: only the baseline, nothing to multiply yet.
        if (!s_exp_seen[id]) {
            s_exp_seen[id] = true;
            s_last_exp[id] = now;
            continue;
        }

        if (live) {
            const int32_t gained = now - s_last_exp[id];
            const int32_t extra = extra_for_multiplier(gained, s_weapon_exp_multiplier, now);

            if (extra > 0) {
                memory.write<int32_t>(at, now + extra);
                s_last_exp[id] = now + extra;
                continue;
            }
        }

        s_last_exp[id] = now;
    }
}

// The line naming the cheats that are on, as cheats::status_line (shared with rac1) does, with the
// weapon exp multiplier (not part of the shared cheats::State) after it when it is not x1.
std::string full_status() {
    std::string line = cheats::status_line(s_state);

    if (s_weapon_exp_multiplier > 1) {
        const std::string part = "weapon exp x" + std::to_string(s_weapon_exp_multiplier);
        line += line.empty() ? "Cheats: " + part : ", " + part;
    }

    return line;
}

void show_status() {
    const std::string line = s_show_status ? full_status() : std::string();
    const uint32_t loads = s_mod->has_play() ? s_mod->play_status().loads : 0u;

    if (s_shown_once && line == s_shown && loads == s_shown_loads) {
        return;
    }

    std::vector<openrac_hud_text> lines;

    if (!line.empty()) {
        openrac_hud_text text{};
        line.copy(text.text, sizeof text.text - 1);
        text.x = kStatusX;
        text.y = kStatusY;
        text.scale = kStatusScale;
        text.rgba[0] = 128;
        text.rgba[1] = 128;
        text.rgba[2] = 128;
        text.rgba[3] = 200;
        text.flags = OPENRAC_HUD_SMALL | OPENRAC_HUD_SHADOW;
        lines.push_back(text);
    }

    // Outside a level the port refuses the line: try again at the next frame.
    if (!s_mod->hud_text_set(lines) && !line.empty()) {
        return;
    }

    s_shown = line;
    s_shown_loads = loads;
    s_shown_once = true;
}

void show_page() {
    if (!s_has_page) {
        return;
    }

    const std::vector<std::string> off_on = {"Off", "On"};
    openrac::UiContent content;
    content.title = "Cheats";
    content.items = {
        openrac::UiItem::choice_of("Invincibility", off_on, s_state.invincible ? 1u : 0u),
        openrac::UiItem::choice_of("Infinite ammo", off_on, s_state.infinite_ammo ? 1u : 0u),
        openrac::UiItem::choice_of(
            "Bolt multiplier",
            cheats::multiplier_names(),
            static_cast<uint32_t>(cheats::multiplier_index(s_state.multiplier))
        ),
        openrac::UiItem::choice_of(
            "Weapon experience multiplier",
            cheats::multiplier_names(),
            static_cast<uint32_t>(cheats::multiplier_index(s_weapon_exp_multiplier))
        ),
        openrac::UiItem::button("Refill ammo"),
        openrac::UiItem::button("Refill health"),
        openrac::UiItem::button("Give " + std::to_string(cheats::k_bolt_gift) + " bolts"),
        openrac::UiItem::button("Give " + std::to_string(kPlatinumBoltGift) + " platinum bolts"),
    };
    s_page.set(content);
}

int row_choice(int row, int& count) {
    count = 2;

    switch (row) {
        case ROW_INVINCIBLE:
            return s_state.invincible ? 1 : 0;
        case ROW_AMMO:
            return s_state.infinite_ammo ? 1 : 0;
        case ROW_BOLTS:
            count = static_cast<int>(cheats::k_multipliers.size());
            return cheats::multiplier_index(s_state.multiplier);
        case ROW_EXP:
            count = static_cast<int>(cheats::k_multipliers.size());
            return cheats::multiplier_index(s_weapon_exp_multiplier);
        default:
            return -1;
    }
}

void on_page(const openrac::UiPage&, const openrac::UiEvent& event) {
    if (event.is(OPENRAC_UI_CHANGE)) {
        int count = 0;
        const int current = row_choice(event.item(), count);

        if (current < 0) {
            return;
        }

        const std::optional<int> next =
            cheats::step_choice(s_intent, current, count, event.value());

        // The cursor moving onto the row: the port's step taken back.
        if (!next) {
            show_page();
            return;
        }

        switch (event.item()) {
            case ROW_INVINCIBLE:
                s_state.invincible = *next != 0;
                trace(std::string("invincibility ") + (s_state.invincible ? "on" : "off"));
                break;
            case ROW_AMMO:
                s_state.infinite_ammo = *next != 0;
                trace(std::string("infinite ammo ") + (s_state.infinite_ammo ? "on" : "off"));

                if (s_state.infinite_ammo) {
                    refill_ammo();
                }

                break;
            case ROW_BOLTS:
                s_state.multiplier = cheats::multiplier_at(*next);
                trace("bolt multiplier x" + std::to_string(s_state.multiplier));
                break;
            case ROW_EXP:
                s_weapon_exp_multiplier = cheats::multiplier_at(*next);
                trace("weapon exp multiplier x" + std::to_string(s_weapon_exp_multiplier));
                break;
            default:
                break;
        }

        show_page();
        return;
    }

    // A button chosen: only by Cross, not by Left, Right or the stick.
    if (event.is(OPENRAC_UI_CHOOSE) && cheats::chooses(s_intent)) {
        if (event.item() == ROW_REFILL) {
            refill_ammo();
        }

        if (event.item() == ROW_HEALTH) {
            refill_health();
        }

        if (event.item() == ROW_GIFT) {
            give_bolts();
        }

        if (event.item() == ROW_PLATINUM) {
            give_platinum_bolts();
        }

        s_page.sound(OPENRAC_UI_SOUND_SELECT);
    }
}

void find_disc(openrac::Mod& mod) {
    s_disc = nullptr;

    for (const auto& disc : kDiscs) {
        if (mod.version() == disc.version) {
            s_disc = &disc;
        }
    }

    if (s_disc == nullptr) {
        throw openrac::Error(
            "cheats knows Going Commando's USA v1.01, PAL and USA v2.00 discs, not "
            + std::string(mod.version())
        );
    }
}

void add_page(openrac::Mod& mod) {
    s_has_page = false;

    if (!mod.has_pause_items()) {
        mod.warn("this OpenRAC has no pause menu items: the cheats stay as the settings say");
        return;
    }

    try {
        s_page = mod.ui_page(on_page);
        mod.ui_pause_item("Cheats", s_page);
        s_has_page = true;
    } catch (const openrac::Error& e) {
        mod.warn(
            std::string("no Cheats item in the pause menu (") + e.what()
            + "): the cheats stay as the settings say"
        );
        return;
    }

    show_page();
}

// ---- OpenRAC's own overlay menu (Alt, Start+Select, or the drawer on a touch screen) ----

enum Action : uint32_t {
    ACTION_INVINCIBLE = 1,
    ACTION_AMMO = 2,
    ACTION_BOLTS = 3,
    ACTION_EXP = 4,
    ACTION_REFILL = 5,
    ACTION_HEALTH = 6,
    ACTION_GIFT = 7,
    ACTION_PLATINUM = 8,
};

bool s_has_menu;
bool s_has_switches;
std::array<std::string, ACTION_EXP> s_labels;
std::array<int, ACTION_EXP> s_values;

std::string action_label(uint32_t action) {
    const auto on_off = [](const char* name, bool on) {
        return s_has_switches ? std::string(name) : std::string(name) + (on ? ": On" : ": Off");
    };

    switch (action) {
        case ACTION_INVINCIBLE:
            return on_off("Invincibility", s_state.invincible);
        case ACTION_AMMO:
            return on_off("Infinite ammo", s_state.infinite_ammo);
        case ACTION_BOLTS:
            return s_has_switches ? std::string("Bolt multiplier")
                                  : "Bolt multiplier: x" + std::to_string(s_state.multiplier);
        case ACTION_EXP:
            return s_has_switches
                       ? std::string("Weapon experience multiplier")
                       : "Weapon experience multiplier: x" + std::to_string(s_weapon_exp_multiplier);
        case ACTION_REFILL:
            return "Refill ammo";
        case ACTION_HEALTH:
            return "Refill health";
        case ACTION_GIFT:
            return "Give " + std::to_string(cheats::k_bolt_gift) + " bolts";
        case ACTION_PLATINUM:
            return "Give " + std::to_string(kPlatinumBoltGift) + " platinum bolts";
        default:
            return std::string();
    }
}

int action_value(uint32_t action) {
    switch (action) {
        case ACTION_INVINCIBLE:
            return s_state.invincible ? 1 : 0;
        case ACTION_AMMO:
            return s_state.infinite_ammo ? 1 : 0;
        case ACTION_BOLTS:
            return cheats::multiplier_index(s_state.multiplier);
        case ACTION_EXP:
            return cheats::multiplier_index(s_weapon_exp_multiplier);
        default:
            return -1;
    }
}

bool set_switch(uint32_t action, int value) {
    if (action == ACTION_BOLTS || action == ACTION_EXP) {
        const std::vector<std::string> names = cheats::multiplier_names();
        std::vector<const char*> values;

        for (const std::string& name : names) {
            values.push_back(name.c_str());
        }

        return s_mod->menu_choice(
            action,
            values.data(),
            static_cast<uint32_t>(values.size()),
            static_cast<uint32_t>(value)
        );
    }

    return s_mod->menu_switch(action, value != 0);
}

void show_menu() {
    if (!s_has_menu) {
        return;
    }

    if (s_has_switches) {
        for (uint32_t action = ACTION_INVINCIBLE; action <= ACTION_EXP; ++action) {
            const int value = action_value(action);
            int& shown = s_values[action - 1];

            if (value == shown) {
                continue;
            }

            set_switch(action, value);
            shown = value;
        }

        return;
    }

    const openrac_api& api = s_mod->api();

    for (uint32_t action = ACTION_INVINCIBLE; action <= ACTION_EXP; ++action) {
        std::string label = action_label(action);
        std::string& shown = s_labels[action - 1];

        if (label == shown) {
            continue;
        }

        api.developer_menu_set_label(s_mod->handle(), action, label.c_str());
        shown = std::move(label);
    }
}

void take_menu() {
    const openrac_api& api = s_mod->api();
    bool changed = false;

    while (const uint32_t action = api.take_developer_menu_action(s_mod->handle())) {
        if (s_has_switches && action <= ACTION_EXP) {
            const int value = s_mod->menu_value(action);
            s_values[action - 1] = value;

            if (value == action_value(action)) {
                continue;
            }
        }

        switch (action) {
            case ACTION_INVINCIBLE:
                s_state.invincible = !s_state.invincible;
                trace(std::string("overlay: invincibility ") + (s_state.invincible ? "on" : "off"));
                break;
            case ACTION_AMMO:
                s_state.infinite_ammo = !s_state.infinite_ammo;
                trace(
                    std::string("overlay: infinite ammo ") + (s_state.infinite_ammo ? "on" : "off")
                );

                if (s_state.infinite_ammo) {
                    refill_ammo();
                }

                break;
            case ACTION_BOLTS: {
                const int next = s_has_switches
                                     ? s_values[ACTION_BOLTS - 1]
                                     : (cheats::multiplier_index(s_state.multiplier) + 1)
                                           % static_cast<int>(cheats::k_multipliers.size());
                s_state.multiplier = cheats::multiplier_at(next);
                trace("overlay: bolt multiplier x" + std::to_string(s_state.multiplier));
                break;
            }
            case ACTION_EXP: {
                const int next = s_has_switches
                                     ? s_values[ACTION_EXP - 1]
                                     : (cheats::multiplier_index(s_weapon_exp_multiplier) + 1)
                                           % static_cast<int>(cheats::k_multipliers.size());
                s_weapon_exp_multiplier = cheats::multiplier_at(next);
                trace("overlay: weapon exp multiplier x" + std::to_string(s_weapon_exp_multiplier));
                break;
            }
            case ACTION_REFILL:
                refill_ammo();
                break;
            case ACTION_HEALTH:
                refill_health();
                break;
            case ACTION_GIFT:
                if (in_level()) {
                    give_bolts();
                }

                break;
            case ACTION_PLATINUM:
                if (in_level()) {
                    give_platinum_bolts();
                }

                break;
            default:
                break;
        }

        changed = changed || action <= ACTION_EXP;
    }

    if (changed) {
        show_page();
    }
}

void add_menu(openrac::Mod& mod) {
    s_has_menu = false;
    s_has_switches = mod.has_menu_switches();
    const openrac_api& api = mod.api();

    if (api.api_minor < 10 || api.developer_menu == nullptr
        || api.take_developer_menu_action == nullptr || api.developer_menu_set_label == nullptr) {
        return;
    }

    std::vector<std::string> labels;
    std::vector<openrac_developer_menu_item> items;

    for (uint32_t action = ACTION_INVINCIBLE; action <= ACTION_PLATINUM; ++action) {
        labels.push_back(action_label(action));
    }

    for (uint32_t action = ACTION_INVINCIBLE; action <= ACTION_PLATINUM; ++action) {
        items.push_back({labels[action - 1].c_str(), nullptr, action, nullptr});
    }

    if (api.developer_menu(
            mod.handle(), "Cheats", items.data(), static_cast<uint32_t>(items.size())
        )
        != OPENRAC_HOOK_OK) {
        mod.warn("no Cheats menu in OpenRAC's overlay: the pause page still switches them");
        return;
    }

    s_has_menu = true;

    for (uint32_t action = ACTION_INVINCIBLE; action <= ACTION_EXP; ++action) {
        s_labels[action - 1] = labels[action - 1];
        s_values[action - 1] = -1;

        if (s_has_switches && set_switch(action, action_value(action))) {
            s_values[action - 1] = action_value(action);
        }
    }

    mod.on_tick_boundary([](uint32_t) {
        take_menu();
        show_menu();
    });
}

}  // namespace

void rac2_load(openrac::Mod& mod) {
    s_mod = &mod;
    find_disc(mod);

    s_state = {};
    s_state.invincible = mod.setting<bool>("invincible");
    s_state.infinite_ammo = mod.setting<bool>("infinite_ammo");
    s_state.infinite_air = false;  // no oxygen in Going Commando
    s_state.multiplier = cheats::parse_multiplier(mod.setting<std::string>("bolt_multiplier"));
    s_weapon_exp_multiplier =
        cheats::parse_multiplier(mod.setting<std::string>("weapon_exp_multiplier"));
    s_show_status = mod.setting<bool>("show_status");
    s_trace = mod.setting<bool>("trace");
    s_shown.clear();
    s_shown_loads = 0;
    s_shown_once = false;
    s_last_exp.fill(0);
    s_exp_seen.fill(false);

    // Invincibility: a hit with health to take is not passed on.
    mod.hook<openrac::rac2::Hero_TakeDamage>([](auto original, int32_t amount) {
        if (s_state.invincible && amount > 0) {
            return;
        }

        original(amount);
    });

    // Infinite ammo: the game's own call, taking no rounds (as the difficulty mod's free shot).
    mod.hook<openrac::rac2::Weapon_TakeAmmo>(
        [](auto original, int32_t item, int32_t amount) -> int32_t {
            if (s_state.infinite_ammo && amount > 0) {
                return original(item, 0);
            }

            return original(item, amount);
        }
    );

    // The bolt multiplier: the game counts the coin, then the rest of the multiple is added.
    mod.hook<openrac::rac2::Bolt_Collect>([](auto original, uint32_t coin) {
        if (s_state.multiplier <= 1) {
            original(coin);
            return;
        }

        const int32_t before = s_mod->bolts(0);
        original(coin);
        const int32_t after = s_mod->bolts(0);
        const int32_t extra = cheats::extra_bolts(after - before, s_state.multiplier, after);

        if (extra > 0) {
            s_mod->bolts(extra);
        }
    });

    add_page(mod);
    add_menu(mod);

    s_intent = cheats::Intent::Unknown;
    mod.on_pad([](int port, uint8_t* report, int size) {
        if (port == 0) {
            s_intent = cheats::read_intent(report, size);
        }
    });

    mod.on_frame([] {
        apply_exp_multiplier();
        show_status();
    });

    const std::string on = full_status();
    mod.info(
        std::string("cheats ready (Going Commando, ") + s_disc->version + "): "
        + (s_has_page ? "Cheats in the pause menu's Options" : "no pause page")
        + (s_has_menu ? " and OpenRAC's overlay" : "") + (on.empty() ? ", none on" : ", " + on)
    );
}
