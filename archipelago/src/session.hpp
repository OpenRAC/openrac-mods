// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The Archipelago protocol for one slot, apart from any socket: it takes the server's messages
// (JSON arrays of packets) and gives the messages to send back, and keeps what the game side asks
// for (the items received, the lines to show, what each location holds). The client
// (ap_client.cpp) runs it under a lock on its thread; the tests feed it the server's packets.
//
// The packets are the network protocol's (Archipelago's docs/network protocol.md): RoomInfo,
// Connected, ConnectionRefused, ReceivedItems, LocationInfo, DataPackage, RoomUpdate, PrintJSON;
// and from here Connect, GetDataPackage, LocationScouts, LocationChecks, StatusUpdate, Sync.
#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json_fwd.hpp>

namespace ap {

struct SessionConfig {
    std::string game;
    std::string slot;
    std::string password;
    std::string uuid;
};

class Session {
public:
    explicit Session(SessionConfig config);

    // A new connection is open: what the last one knew of the room is forgotten (the items and
    // what was learnt of the locations stay until the server says otherwise).
    void on_open();

    // The connection is gone.
    void on_close();

    // One message from the server; the replies go on out.
    void on_message(const std::string& text, std::vector<std::string>& out);

    // A location found, and the goal reached: sent now (onto out) when connected, else kept for
    // the connection.
    void check(std::int64_t location, std::vector<std::string>& out);
    void goal(std::vector<std::string>& out);

    // The locations the loaded save has had, at a level start, and its memory card slot (-1: none
    // known, a new game or a port without it). They are sent unless the save is another seed's:
    // its own data names another room (save_room), or, without that, the book says its slot holds
    // another room's game, or, with no word in the book either, it has checks
    // the server never saw from this slot and lacks some it saw. Judged when connected (now, or on
    // the connection); a save of this room's is then written in the book.
    void save_loaded(const std::vector<std::int64_t>& had, int card_slot, std::vector<std::string>& out);

    // The game in progress was just saved into memory card slot `card_slot`: that slot now holds
    // this room's game (unless the game in progress is another seed's).
    void save_written(int card_slot);

    // The room the loaded save says it belongs to, from the data the port keeps beside the save
    // (interface 1.16): its seed name and slot name. Given before save_loaded, it outranks the
    // book, which only knows this machine's memory card slots. start_game forgets it.
    void save_room(const std::string& seed, const std::string& slot);

    // The room the game in progress belongs to, for the port to keep with its saves: true, with
    // this room's seed and slot names, once connected and the game is known to be this room's (a
    // new game, or a save judged this seed's); false otherwise, and for another seed's game.
    bool game_room(std::string& seed, std::string& slot) const;

    // The save data's text for a room, and back; false for text that is not one.
    static std::string room_text(const std::string& seed, const std::string& slot);
    static bool parse_room_text(const std::string& text, std::string& seed, std::string& slot);

    // Only a real NewGameInit may replace another seed after a successful overwrite.
    void start_game(bool fresh, std::vector<std::string>& out);

    // Which room's game each memory card slot holds: the room's seed name and the player's slot
    // name. The client keeps it in the mod's folder; changed() says it has to be written again.
    struct Book {
        std::map<int, std::pair<std::string, std::string>> slots;
        bool changed = false;
    };
    Book& book() { return book_; }

    // The last save judged was another seed's: its checks are not sent.
    bool foreign_save() const { return foreign_; }

    bool connected() const { return connected_; }

    bool refused() const { return refused_; }

    bool synced() const { return synced_; }

    // Unknown until connected and the save is judged; never apply room settings to a foreign save.
    int starting_planet() const {
        return connected_ && save_judged_ && !foreign_ ? starting_planet_ : -1;
    }

    int new_game_plus() const {
        return connected_ && save_judged_ && !foreign_ ? int(new_game_plus_) : -1;
    }

    int shuffle_gold_weapons() const {
        return connected_ && save_judged_ && !foreign_ ? int(shuffle_gold_weapons_) : -1;
    }

    int shuffle_items() const { return connected_ && save_judged_ && !foreign_ ? int(shuffle_items_) : -1; }

    // A number option of the slot data (kNumberOptions), -1 until known as above or when absent.
    int option(const std::string& name) const {
        const auto it = options_.find(name);
        return connected_ && save_judged_ && !foreign_ && it != options_.end() ? it->second : -1;
    }

    // The item id a progressive item's `index`th copy gives ("pack_order", "nanotech_order"), -1
    // for none.
    std::int64_t order(const std::string& name, int index) const {
        const auto it = orders_.find(name);
        if (!connected_ || it == orders_.end() || index < 0 || index >= int(it->second.size())) return -1;
        return it->second[std::size_t(index)];
    }
    int npc_infobots() const { return connected_ && save_judged_ && !foreign_ ? int(npc_infobots_) : -1; }

    const std::string& refusal() const { return refusal_; }

    // The items received, as this mod's ids (panda_world.hpp: one of Panda291's world's that gives
    // nothing here is -1).
    const std::vector<std::int64_t>& items() const { return game_items_; }

    // The game this slot was connected as: this mod's own world's, or Panda291's ("Ratchet and
    // Clank"), which the room's games choose.
    const std::string& game() const { return game_; }
    bool panda() const { return panda_; }

    std::uint32_t generation() const { return generation_; }

    // The next line to show, oldest first; false when there is none.
    bool next_message(std::string& out);
    void add_message(std::string text);

    // What a location of this slot holds: true, its item and whether it is this slot's.
    bool location_item(std::int64_t location, std::int64_t& item, bool& own) const;

    bool location_hint(std::int64_t location, std::string& out) const;
    bool location_presentation(std::int64_t location, std::int64_t& item, bool& same_game, std::string& label) const;

    int slot() const { return slot_; }

    // The mod's page in the launcher (ui/index.html): the room, the items this slot received (each
    // with who sent it and from where) and what each of its locations holds, as the JSON the page
    // reads from its store. page_generation() changes whenever any of it may have.
    std::string page() const;
    std::uint32_t page_generation() const { return page_generation_; }

    // The room's seed name (RoomInfo), "" until the server sends it. A room the Archipelago host
    // serves sits in <output>/AP_<seed name>/, its spoiler AP_<seed name>_Spoiler.txt there.
    const std::string& room() const { return seed_name_; }

private:
    struct Player {
        std::string alias;
        std::string game;
    };

    // An item the server sent this slot: from `location` of `player`'s world.
    struct Received {
        std::int64_t item;
        std::int64_t location;
        int player;
    };

    void on_packet(const nlohmann::json& packet, std::vector<std::string>& out);
    std::string connect_packet() const;
    // One of this mod's locations as the server knows it (-1: none in this world), and back.
    std::int64_t location_out(std::int64_t location) const;
    std::int64_t location_in(std::int64_t location) const;
    // An item of `owner`'s as this mod's id when it is this game's, else as the server gave it.
    std::int64_t item_in(std::int64_t item, int owner) const;
    void read_players(const nlohmann::json& packet);
    void read_checked(const nlohmann::json& packet);
    void judge_save(std::vector<std::string>& out);
    void bind(int card_slot);
    void flush(std::vector<std::string>& out);
    std::string player_name(int slot) const;
    std::string item_name(std::int64_t item, int owner) const;
    std::string location_name(std::int64_t location, int owner) const;
    std::string render(const nlohmann::json& data) const;

    SessionConfig config_;
    std::string game_;            // the game connected as (config_.game, or Panda291's)
    bool panda_ = false;          // connected as Panda291's world
    bool panda_tried_ = false;    // the server refused this mod's game: Panda291's tried
    bool connected_ = false;
    bool refused_ = false;
    bool synced_ = false;
    bool goal_ = false;
    bool goal_sent_ = false;
    std::string refusal_;
    int slot_ = -1;
    int team_ = 0;

    std::vector<std::int64_t> items_;       // as the server sent them
    std::vector<std::int64_t> game_items_;  // the same, as this mod's ids
    std::vector<Received> received_;  // items_, with where each came from
    std::uint32_t generation_ = 0;
    std::uint32_t page_generation_ = 0;
    // The locations below are this mod's ids: the server's are turned into them as they come in, and
    // back as they go out (location_in, location_out), for Panda291's world numbers them its own way.
    std::set<std::int64_t> pending_;  // checks not yet sent on this connection
    std::set<std::int64_t> found_;    // every check made, sent again on each connection
    std::set<std::int64_t> live_;     // the checks made in play (not read from a save)
    std::set<std::int64_t> checked_;  // the server's checked locations of this slot
    std::set<std::int64_t> room_;     // every location of this slot in this room
    std::set<std::int64_t> save_;     // the last save's locations, to judge
    bool save_waiting_ = false;       // save_ not judged yet
    bool foreign_ = false;
    bool fresh_game_ = false;
    bool save_judged_ = false;
    int starting_planet_ = 0;
    bool new_game_plus_ = false;
    bool shuffle_gold_weapons_ = false;
    bool npc_infobots_ = false;
    bool shuffle_items_ = false;
    std::map<std::string, int> options_;
    std::map<std::string, std::vector<std::int64_t>> orders_;
    int save_slot_ = -1;     // the memory card slot of save_
    int unbound_ = -1;       // a slot saved into before the room's seed was known
    std::pair<std::string, std::string> save_room_;  // the loaded save's own room (save_room)
    bool has_save_room_ = false;
    std::string seed_name_;  // RoomInfo's seed_name
    Book book_;
    std::map<std::string, std::string> checksums_;  // each game's data package as loaded
    std::map<int, Player> players_;
    std::map<std::string, std::map<std::int64_t, std::string>> item_names_;      // by game
    std::map<std::string, std::map<std::int64_t, std::string>> location_names_;  // by game
    std::map<std::int64_t, std::pair<std::int64_t, int>> scouted_;
    std::deque<std::string> messages_;
};

// The Playthrough section of an Archipelago spoiler log (its "N: {" ... "}" lines, without the
// "Playthrough:" heading), "" when it has none; at most max_bytes, cut at a line's end.
std::string playthrough_section(const std::string& spoiler, std::size_t max_bytes = 900000);

// The page's playthrough store (ui/page.js reads it with storeGet("playthrough")):
// {version: 1, room, file, looked, text}: the spoiler file it came from ("" for none found), the
// folder it was looked for in, and its Playthrough section (null when no spoiler was found).
std::string playthrough_page(const std::string& room, const std::string& file,
                             const std::string& looked, const std::string* section);

}  // namespace ap
