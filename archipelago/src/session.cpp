// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The protocol for one slot (session.hpp).
#include "session.hpp"

#include "ap_ids.h"
#include "ap_npc_infobots.h"
#include "panda_world.hpp"

#include <algorithm>
#include <iterator>
#include <cstdlib>

#include <nlohmann/json.hpp>

namespace ap {

namespace {

using nlohmann::json;

// The protocol version the client speaks (Archipelago 0.6.8): the server only checks it is new
// enough for the world.
constexpr int kVersionMajor = 0;
constexpr int kVersionMinor = 6;
constexpr int kVersionBuild = 8;

// items_handling: every item, from other worlds, this world's own and the starting inventory.
constexpr int kItemsHandling = 0b111;

// StatusUpdate's CLIENT_GOAL.
constexpr int kClientGoal = 30;

// The lines kept for the game side at most: older ones go first.
constexpr std::size_t kMaxMessages = 32;

// A whole number of a packet, or `fallback` when it is missing or another type.
std::int64_t int_of(const json& j, const char* key, std::int64_t fallback) {
    const auto it = j.find(key);
    return it != j.end() && it->is_number_integer() ? it->get<std::int64_t>() : fallback;
}

// A text of a packet, or "" when it is missing or another type.
std::string text_of(const json& j, const char* key) {
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

// One packet as the list the server takes.
std::string packet(json p) {
    return json::array({std::move(p)}).dump();
}

}  // namespace

Session::Session(SessionConfig config) : config_(std::move(config)), game_(config_.game) {}

std::int64_t Session::location_out(std::int64_t location) const {
    return panda_ ? panda::location_out(location) : location;
}

std::int64_t Session::location_in(std::int64_t location) const {
    return panda_ ? panda::location_in(location) : location;
}

std::int64_t Session::item_in(std::int64_t item, int owner) const {
    if (!panda_) return item;
    const auto player = players_.find(owner);
    const bool mine = owner == slot_ || (player != players_.end() && player->second.game == game_);
    return mine ? panda::item_in(item) : item;
}

std::string Session::connect_packet() const {
    return packet(
        {{"cmd", "Connect"},
         {"password", config_.password},
         {"game", game_},
         {"name", config_.slot},
         {"uuid", config_.uuid},
         {"version",
          {{"major", kVersionMajor},
           {"minor", kVersionMinor},
           {"build", kVersionBuild},
           {"class", "Version"}}},
         {"items_handling", kItemsHandling},
         {"tags", json::array()},
         {"slot_data", true}}
    );
}

void Session::on_open() {
    save_waiting_ = save_waiting_ || save_judged_;
    save_judged_ = false;
    connected_ = false;
    synced_ = false;
    goal_sent_ = false;
    pending_ = found_;
}

void Session::on_close() {
    connected_ = false;
    synced_ = false;
}

void Session::add_message(std::string text) {
    // A full queue drops its oldest line.
    if (messages_.size() >= kMaxMessages) {
        messages_.pop_front();
    }

    messages_.push_back(std::move(text));
}

bool Session::next_message(std::string& out) {
    // Nothing to show.
    if (messages_.empty()) {
        return false;
    }

    out = std::move(messages_.front());
    messages_.pop_front();
    return true;
}

bool Session::location_item(std::int64_t location, std::int64_t& item, bool& own) const {
    const auto it = scouted_.find(location);

    // Not told yet.
    if (it == scouted_.end()) {
        return false;
    }

    item = item_in(it->second.first, it->second.second);
    own = it->second.second == slot_;
    return true;
}

bool Session::location_hint(std::int64_t location, std::string& out) const {
    const auto it = scouted_.find(location);
    if (it == scouted_.end()) return false;
    out = item_name(it->second.first, it->second.second);
    if (it->second.second != slot_) {
        out += " for " + player_name(it->second.second);
    }
    return true;
}

bool Session::location_presentation(std::int64_t location, std::int64_t& item, bool& same_game, std::string& label) const {
    const auto it = scouted_.find(location);
    if (it == scouted_.end()) return false;
    const int owner = it->second.second;
    item = item_in(it->second.first, owner);
    const auto player = players_.find(owner);
    same_game = owner == slot_ || (player != players_.end() && player->second.game == game_);
    label = item_name(it->second.first, owner);
    if (owner != slot_) label += " for " + player_name(owner);
    return true;
}

void Session::check(std::int64_t location, std::vector<std::string>& out) {
    // Play on another seed's save is that seed's.
    if (foreign_) {
        return;
    }

    live_.insert(location);
    ++page_generation_;

    // Known already: sent before (or waiting to be).
    if (!found_.insert(location).second) {
        return;
    }

    pending_.insert(location);
    flush(out);
}

void Session::start_game(bool fresh, std::vector<std::string>& out) {
    fresh_game_ = fresh;
    foreign_ = false;
    save_judged_ = save_waiting_ = false;
    save_slot_ = unbound_ = -1;
    save_room_ = {};
    has_save_room_ = false;
    save_.clear(); live_.clear(); found_.clear(); pending_.clear();
    goal_ = goal_sent_ = false;
    // Discard unsent progress from the previous game, retaining connection packets.
    for (auto it = out.begin(); it != out.end();) {
        auto packets = json::parse(*it);
        for (auto p = packets.begin(); p != packets.end();) {
            const auto cmd = text_of(*p, "cmd");
            p = cmd == "LocationChecks" || cmd == "StatusUpdate" ? packets.erase(p) : std::next(p);
        }
        if (packets.empty()) it = out.erase(it);
        else { *it = packets.dump(); ++it; }
    }
}

void Session::save_loaded(
    const std::vector<std::int64_t>& had, int card_slot, std::vector<std::string>& out
) {
    save_ = std::set<std::int64_t>(had.begin(), had.end());
    save_slot_ = card_slot;
    save_waiting_ = true;
    save_judged_ = false;

    if (connected_) {
        judge_save(out);
    }
}

void Session::save_written(int card_slot) {
    // A save of another seed's game stays that seed's.
    if (foreign_) {
        return;
    }

    if (!connected_ || seed_name_.empty() || (!fresh_game_ && !save_judged_)) {
        unbound_ = card_slot;
    } else {
        bind(card_slot);
        fresh_game_ = false;
    }
}

void Session::save_room(const std::string& seed, const std::string& slot) {
    save_room_ = {seed, slot};
    has_save_room_ = !seed.empty();
}

bool Session::game_room(std::string& seed, std::string& slot) const {
    if (!connected_ || seed_name_.empty() || foreign_ || !(fresh_game_ || save_judged_)) {
        return false;
    }

    seed = seed_name_;
    slot = config_.slot;
    return true;
}

std::string Session::room_text(const std::string& seed, const std::string& slot) {
    return json{{"seed", seed}, {"slot", slot}}.dump();
}

bool Session::parse_room_text(const std::string& text, std::string& seed, std::string& slot) {
    const json data = json::parse(text, nullptr, false);

    if (!data.is_object() || !data.contains("seed") || !data["seed"].is_string()
        || !data.contains("slot") || !data["slot"].is_string()) {
        return false;
    }

    seed = data["seed"].get<std::string>();
    slot = data["slot"].get<std::string>();
    return !seed.empty();
}

// The memory card slot holds this room's game now.
void Session::bind(int card_slot) {
    if (card_slot < 0 || seed_name_.empty()) {
        return;
    }

    const std::pair<std::string, std::string> mine{seed_name_, config_.slot};
    auto& entry = book_.slots[card_slot];

    if (entry != mine) {
        entry = mine;
        book_.changed = true;
    }
}

void Session::judge_save(std::vector<std::string>& out) {
    save_waiting_ = false;

    // A skill point's flag in a room without them is no check, and no sign of another seed.
    for (auto it = save_.begin(); it != save_.end();) {
        // Nor is a place Panda291's world has no location for (the starting Bomb Glove).
        const bool optional = ap_id_is_skill(*it) || ap_id_is_npc(*it) || location_out(*it) < 0;
        it = optional && room_.count(*it) == 0 ? save_.erase(it) : std::next(it);
    }

    bool extra = false;
    bool lacking = false;

    // A check of the save's the server never saw, and not made in this play.
    for (const std::int64_t id : save_) {
        extra |= checked_.count(id) == 0 && live_.count(id) == 0;
    }

    // A check the server saw that the save lacks.
    for (const std::int64_t id : checked_) {
        lacking |= save_.count(id) == 0;
    }

    // The save's own word first: the room its data names, which goes wherever the save goes. Then
    // the book's: the slot's room on this machine, when it is known. Else the checks.
    const std::pair<std::string, std::string> mine{seed_name_, config_.slot};
    const auto known = book_.slots.find(save_slot_);
    const bool booked = save_slot_ >= 0 && known != book_.slots.end() && !seed_name_.empty();
    bool foreign = false;

    if (fresh_game_) {
        foreign = false;
    } else if (has_save_room_ && !seed_name_.empty()) {
        foreign = save_room_ != mine;
    } else if (booked) {
        foreign = known->second != mine;
    } else {
        foreign = extra && lacking;
    }

    if (foreign && !foreign_) {
        add_message("Archipelago: this save is not this seed's: its checks are not sent");
    }

    foreign_ = foreign;
    save_judged_ = true;

    if (foreign) {
        unbound_ = -1;
        return;
    }

    if (!fresh_game_) bind(save_slot_);
    if (unbound_ >= 0) {
        const int slot = unbound_;
        unbound_ = -1;
        save_written(slot);
    }

    for (const std::int64_t id : save_) {
        if (found_.insert(id).second) {
            pending_.insert(id);
        }
    }

    flush(out);
}

void Session::goal(std::vector<std::string>& out) {
    goal_ = true;
    flush(out);
}

// What waits to be sent, when connected: the checks, then the goal.
void Session::flush(std::vector<std::string>& out) {
    // Not in the room: they wait.
    if (!connected_) {
        return;
    }

    // Every pending check in one packet, as the server's ids (a place the world has none for is
    // no check).
    std::vector<std::int64_t> checks;
    for (const std::int64_t location : pending_) {
        const std::int64_t id = location_out(location);
        if (id >= 0) checks.push_back(id);
    }
    pending_.clear();
    if (!checks.empty()) {
        out.push_back(packet({{"cmd", "LocationChecks"}, {"locations", checks}}));
    }

    // The goal, once per connection.
    if (goal_ && !goal_sent_) {
        out.push_back(packet({{"cmd", "StatusUpdate"}, {"status", kClientGoal}}));
        goal_sent_ = true;
    }
}

std::string Session::player_name(int slot) const {
    const auto it = players_.find(slot);
    // A slot the server named without an alias (slot_info alone) is still "player N".
    return it != players_.end() && !it->second.alias.empty() ? it->second.alias
                                                             : "player " + std::to_string(slot);
}

std::string Session::item_name(std::int64_t item, int owner) const {
    const auto player = players_.find(owner);
    const auto game =
        player != players_.end() ? item_names_.find(player->second.game) : item_names_.end();

    // The owner's game names it, when its data package came.
    if (game != item_names_.end()) {
        const auto it = game->second.find(item);

        if (it != game->second.end()) {
            return it->second;
        }
    }

    return "item " + std::to_string(item);
}

std::string Session::location_name(std::int64_t location, int owner) const {
    const auto player = players_.find(owner);
    const auto game = player != players_.end() ? location_names_.find(player->second.game)
                                               : location_names_.end();

    // The owner's game names it, when its data package came.
    if (game != location_names_.end()) {
        const auto it = game->second.find(location);

        if (it != game->second.end()) {
            return it->second;
        }
    }

    return "location " + std::to_string(location);
}

// A PrintJSON's text parts as one line, the ids named.
std::string Session::render(const json& data) const {
    std::string line;

    // Each part, by its type.
    for (const json& part : data) {
        // A part that is not an object has nothing to say.
        if (!part.is_object()) {
            continue;
        }

        const std::string type = text_of(part, "type");
        const std::string text = text_of(part, "text");
        const int owner = int(int_of(part, "player", slot_));
        char* end = nullptr;
        const long long id = std::strtoll(text.c_str(), &end, 10);
        const bool numeric = !text.empty() && end != nullptr && *end == 0;

        // The ids become names; the rest is its text.
        if (type == "player_id" && numeric) {
            line += int(id) == slot_ ? "you" : player_name(int(id));
        } else if (type == "item_id" && numeric) {
            line += item_name(id, owner);
        } else if (type == "location_id" && numeric) {
            line += location_name(id, owner);
        } else {
            line += text;
        }
    }

    // The server's line for an item found for oneself: "you found their X" says "your".
    static const std::string kSelf = "you found their ";

    if (line.rfind(kSelf, 0) == 0) {
        line = "You found your " + line.substr(kSelf.size());
    } else if (!line.empty() && line[0] >= 'a' && line[0] <= 'z') {
        line[0] = char(line[0] - 'a' + 'A');
    }

    return line;
}

void Session::read_players(const json& p) {
    const auto players = p.find("players");

    // Each player's name to show.
    if (players != p.end() && players->is_array()) {
        for (const json& player : *players) {
            if (player.is_object() && int_of(player, "team", team_) == team_) {
                players_[int(int_of(player, "slot", -1))].alias = text_of(player, "alias");
            }
        }
    }
}

void Session::read_checked(const json& p) {
    const auto checked = p.find("checked_locations");

    if (checked != p.end() && checked->is_array()) {
        for (const json& id : *checked) {
            const std::int64_t location = id.is_number_integer() ? location_in(id.get<std::int64_t>()) : -1;
            if (location >= 0) {
                checked_.insert(location);
            }
        }
    }
}

void Session::on_message(const std::string& text, std::vector<std::string>& out) {
    const json packets = json::parse(text, nullptr, false);

    // Not a list of packets: nothing the protocol knows.
    if (!packets.is_array()) {
        return;
    }

    // Each packet in its order.
    for (const json& p : packets) {
        // A packet is an object with a command.
        if (p.is_object()) {
            on_packet(p, out);
        }
    }

    // Any packet may change what the page shows (an item, a name, a check made elsewhere).
    ++page_generation_;
}

std::string Session::page() const {
    // The newest items, when a long game has had more than the page can hold (the launcher's store
    // takes 1 MB).
    constexpr std::size_t kMaxReceived = 4000;
    json received = json::array();
    const std::size_t from = received_.size() > kMaxReceived ? received_.size() - kMaxReceived : 0;

    for (std::size_t i = from; i < received_.size(); ++i) {
        const Received& r = received_[i];
        // Player 0 is the server: the starting inventory, or an item given by a command.
        const std::string sender =
            r.player == slot_ ? "you" : r.player == 0 ? "the server" : player_name(r.player);
        json entry = {{"n", i + 1}, {"item", item_name(r.item, slot_)}, {"from", sender}};
        if (r.location >= 0 && r.player != 0) {
            entry["where"] = location_name(r.location, r.player);
        }
        received.push_back(std::move(entry));
    }

    // Each of this slot's locations the server named, what it holds and whether it was checked.
    json locations = json::array();
    for (const std::int64_t location : room_) {
        json entry = {
            {"where", location_name(location_out(location), slot_)},
            {"checked", checked_.count(location) != 0 || found_.count(location) != 0}
        };
        const auto it = scouted_.find(location);
        if (it != scouted_.end()) {
            entry["item"] = item_name(it->second.first, it->second.second);
            if (it->second.second != slot_) {
                entry["for"] = player_name(it->second.second);
            }
        }
        locations.push_back(std::move(entry));
    }

    return json{
        {"version", 1},
        {"room", seed_name_},
        {"slot", slot_ >= 0 ? player_name(slot_) : config_.slot},
        {"connected", connected_},
        {"received", std::move(received)},
        {"locations", std::move(locations)}
    }.dump();
}

void Session::on_packet(const json& p, std::vector<std::string>& out) {
    const std::string cmd = text_of(p, "cmd");

    if (cmd == "RoomInfo") {
        seed_name_ = text_of(p, "seed_name");
        game_ = config_.game;
        panda_ = panda_tried_ = false;

        // The names of the room's games not known yet (or changed since), then the connection.
        json games = json::array();
        const auto list = p.find("games");
        const auto sums = p.find("datapackage_checksums");

        if (list != p.end() && list->is_array()) {
            for (const json& game : *list) {
                if (!game.is_string()) {
                    continue;
                }

                const std::string name = game.get<std::string>();
                // A room with Panda291's world and not this mod's own is played as theirs.
                if (name == panda::kGame && std::find(list->begin(), list->end(), config_.game) == list->end()) {
                    game_ = name;
                    panda_ = true;
                }
                const auto known = checksums_.find(name);
                const std::string sum =
                    sums != p.end() && sums->is_object() ? text_of(*sums, name.c_str()) : "";

                if (known == checksums_.end() || sum.empty() || known->second != sum) {
                    games.push_back(name);
                }
            }
        }

        if (!games.empty()) {
            out.push_back(packet({{"cmd", "GetDataPackage"}, {"games", games}}));
        }

        out.push_back(connect_packet());
    } else if (cmd == "Connected") {
        starting_planet_ = 0;
        new_game_plus_ = false;
        shuffle_gold_weapons_ = false;
        npc_infobots_ = false;
        shuffle_items_ = false;
        options_.clear();
        orders_.clear();
        const auto data = p.find("slot_data");
        if (data != p.end() && data->is_object()) {
            // The bolt and progressive options (the APWorld's fill_slot_data): an older world's
            // slot data has none, and the mod then keeps the game's own behaviour.
            static const char* const kNumberOptions[] = {
                "pack_size_gold_bolts", "pack_size_bolts", "metal_bolt_multiplier",
                "enable_bolt_multiplier", "progressive_weapons", "progressive_packs",
                "progressive_nanotech"};
            for (const char* name : kNumberOptions) {
                const auto value = data->find(name);
                if (value != data->end() && value->is_number_integer()) options_[name] = value->get<int>();
                else if (value != data->end() && value->is_boolean()) options_[name] = value->get<bool>();
            }
            // The orders, as this mod's items (Panda291's world names them its own way).
            for (const auto& [name, key] :
                 {std::pair<const char*, const char*>{"pack_order", panda_ ? "progressive_packs_order" : "pack_order"},
                  {"nanotech_order", panda_ ? "progressive_nanotech_order" : "nanotech_order"}}) {
                const auto list = data->find(key);
                if (list == data->end() || !list->is_array()) continue;
                auto& ids = orders_[name];
                for (const auto& id : *list) {
                    if (id.is_number_integer()) {
                        ids.push_back(panda_ ? panda::item_in(id.get<std::int64_t>()) : id.get<std::int64_t>());
                    }
                }
            }
            // Panda291's world gives the starting planet as its item (100 + the level). Novalis is
            // the game's own start: the tutorial is played.
            const auto start = data->find("starting_planet");
            int planet = start != data->end() && start->is_number_integer() ? start->get<int>() : 0;
            if (panda_) planet = planet > 100 + LEVEL_NOVALIS ? planet - 100 : 0;
            if (planet > 0 && planet < 18) starting_planet_ = planet;
            const auto npc_option = data->find("npc_infobot_checks");
            if (npc_option != data->end()) npc_infobots_ = (npc_option->is_boolean() && npc_option->get<bool>())
                || (npc_option->is_number_integer() && *npc_option == 1);
            const auto items_option=data->find("shuffle_items");
            if (items_option!=data->end()) shuffle_items_=(items_option->is_boolean() && items_option->get<bool>())
                || (items_option->is_number_integer() && items_option->get<int>()==1);
            const auto gold_option = data->find("shuffle_gold_weapons");
            if (gold_option != data->end()) {
                shuffle_gold_weapons_ = (gold_option->is_boolean() && gold_option->get<bool>())
                                       || (gold_option->is_number_integer() && *gold_option == 1);
            }
            const auto option = data->find("start_in_new_game_plus");
            if (option != data->end()) {
                new_game_plus_ = (option->is_boolean() && option->get<bool>())
                                 || (option->is_number_integer() && *option == 1);
            }
            // Panda291's world always has the infobots', gold weapons' and Items menu's locations (a
            // pool left vanilla holds its own items there).
            if (panda_) npc_infobots_ = shuffle_items_ = shuffle_gold_weapons_ = true;
        }
        connected_ = true;
        refused_ = false;
        synced_ = true;
        slot_ = int(int_of(p, "slot", -1));
        team_ = int(int_of(p, "team", 0));
        // The items stay as they were until the server's ReceivedItems (index 0) right after: in
        // between, the game side must not think them gone.
        players_.clear();
        read_players(p);
        checked_.clear();
        read_checked(p);

        const auto slots = p.find("slot_info");

        // Each slot's game, to name its items and locations.
        if (slots != p.end() && slots->is_object()) {
            for (const auto& [key, info] : slots->items()) {
                if (info.is_object()) {
                    players_[std::atoi(key.c_str())].game = text_of(info, "game");
                }
            }
        }

        // What every location of this slot holds, so the game can show it.
        std::vector<std::int64_t> all;
        room_.clear();

        for (const char* key : {"missing_locations", "checked_locations"}) {
            const auto it = p.find(key);

            if (it != p.end() && it->is_array()) {
                for (const json& id : *it) {
                    const std::int64_t location = id.is_number_integer() ? location_in(id.get<std::int64_t>()) : -1;
                    if (location >= 0) {
                        all.push_back(id.get<std::int64_t>());
                        room_.insert(location);
                    }
                }
            }
        }

        if (!all.empty()) {
            out.push_back(
                packet({{"cmd", "LocationScouts"}, {"locations", all}, {"create_as_hint", 0}})
            );
        }

        add_message("Archipelago: connected as " + config_.slot);

        if (save_waiting_) {
            judge_save(out);
        }

        // A save made before the room was known is this room's.
        if (unbound_ >= 0 && !foreign_ && (fresh_game_ || save_judged_)) {
            const int slot = unbound_;
            unbound_ = -1;
            save_written(slot);
        }

        flush(out);
    } else if (cmd == "ConnectionRefused") {
        refused_ = true;
        connected_ = false;
        refusal_.clear();
        const auto errors = p.find("errors");

        // The server's reasons, as it names them (InvalidSlot, InvalidPassword, ...).
        if (errors != p.end() && errors->is_array()) {
            for (const json& e : *errors) {
                if (e.is_string()) {
                    refusal_ += (refusal_.empty() ? "" : ", ") + e.get<std::string>();
                }
            }
        }

        // This mod's game is not the slot's: Panda291's world, once.
        if (refusal_ == "InvalidGame" && !panda_ && !panda_tried_) {
            panda_tried_ = panda_ = true;
            game_ = panda::kGame;
            refused_ = false;
            out.push_back(connect_packet());
            return;
        }

        add_message(
            "Archipelago refused the connection: " + (refusal_.empty() ? "no reason" : refusal_)
        );
    } else if (cmd == "ReceivedItems") {
        const std::int64_t index = int_of(p, "index", -1);
        const auto items = p.find("items");

        // A list out of step with this one: start again from the server's whole list.
        if (index != 0 && index != std::int64_t(items_.size())) {
            out.push_back(packet({{"cmd", "Sync"}}));
            return;
        }

        // The whole list starts again.
        if (index == 0) {
            items_.clear();
            game_items_.clear();
            received_.clear();
        }

        // Each item's id, in order, and where it came from.
        if (items != p.end() && items->is_array()) {
            for (const json& item : *items) {
                if (item.is_object()) {
                    items_.push_back(int_of(item, "item", -1));
                    game_items_.push_back(panda_ ? panda::item_in(items_.back()) : items_.back());
                    received_.push_back(
                        {items_.back(), int_of(item, "location", -1), int(int_of(item, "player", -1))}
                    );
                }
            }
        }

        ++generation_;
    } else if (cmd == "RoomUpdate") {
        // A rename, or checks made elsewhere (another client on the slot, !collect).
        read_players(p);
        read_checked(p);
    } else if (cmd == "LocationInfo") {
        const auto locations = p.find("locations");

        // What each scouted location holds, and for whom.
        if (locations != p.end() && locations->is_array()) {
            for (const json& item : *locations) {
                if (item.is_object()) {
                    const std::int64_t location = location_in(int_of(item, "location", -1));
                    if (location >= 0) {
                        scouted_[location] = {int_of(item, "item", -1), int(int_of(item, "player", -1))};
                    }
                }
            }
        }
    } else if (cmd == "DataPackage") {
        const auto data = p.find("data");
        const json* games = nullptr;

        // data.games, when it is there.
        if (data != p.end() && data->is_object() && data->contains("games")) {
            games = &(*data)["games"];
        }

        // Each game's ids to names.
        if (games != nullptr && games->is_object()) {
            for (const auto& [game, info] : games->items()) {
                if (!info.is_object()) {
                    continue;
                }

                const std::string sum = text_of(info, "checksum");

                if (!sum.empty()) {
                    checksums_[game] = sum;
                }

                for (const auto& [names, into] :
                     {std::pair<const char*, decltype(&item_names_)>{
                          "item_name_to_id", &item_names_
                      },
                      {"location_name_to_id", &location_names_}}) {
                    const auto table = info.find(names);

                    if (table != info.end() && table->is_object()) {
                        for (const auto& [name, id] : table->items()) {
                            if (id.is_number_integer()) {
                                (*into)[game][id.get<std::int64_t>()] = name;
                            }
                        }
                    }
                }
            }
        }
    } else if (cmd == "PrintJSON") {
        const std::string type = text_of(p, "type");
        const auto data = p.find("data");

        // Only the lines that are this slot's: an item it sent or got, a hint for it, a countdown.
        if (data == p.end() || !data->is_array()) {
            return;
        }

        bool mine = type == "Countdown";

        if (type == "ItemSend" || type == "ItemCheat" || type == "Hint") {
            const auto item = p.find("item");
            const int finder =
                item != p.end() && item->is_object() ? int(int_of(*item, "player", -1)) : -1;
            mine = int_of(p, "receiving", -1) == slot_ || finder == slot_;
        }

        if (mine) {
            add_message(render(*data));
        }
    }
}

std::string playthrough_section(const std::string& spoiler, std::size_t max_bytes) {
    std::string out;
    std::size_t at = 0;
    bool inside = false;

    while (at < spoiler.size()) {
        std::size_t end = spoiler.find('\n', at);
        if (end == std::string::npos) {
            end = spoiler.size();
        }
        std::string line = spoiler.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if (!inside) {
            inside = line == "Playthrough:";
            continue;
        }

        // The section ends at the next heading: a line at the margin that is not a step's "N: {"
        // or its closing "}".
        const bool step = !line.empty() && line.back() == '{'
                          && line.find_first_not_of("0123456789") == line.find(':')
                          && line.find(':') > 0;
        if (!line.empty() && line[0] != ' ' && line[0] != '\t' && !step && line != "}") {
            break;
        }
        if (out.size() + line.size() + 1 > max_bytes) {
            break;
        }
        out += line;
        out += '\n';
    }

    // No blank lines at either end.
    const std::size_t first = out.find_first_not_of('\n');
    if (first == std::string::npos) {
        return "";
    }
    out.erase(0, first);
    while (out.size() >= 2 && out[out.size() - 1] == '\n' && out[out.size() - 2] == '\n') {
        out.pop_back();
    }
    return out;
}

std::string playthrough_page(const std::string& room, const std::string& file,
                             const std::string& looked, const std::string* section) {
    json page = {{"version", 1}, {"room", room}, {"file", file}, {"looked", looked}};
    page["text"] = section != nullptr ? json(*section) : json(nullptr);
    // A spoiler in another encoding is not refused: bad bytes are replaced.
    return page.dump(-1, ' ', false, json::error_handler_t::replace);
}

}  // namespace ap
