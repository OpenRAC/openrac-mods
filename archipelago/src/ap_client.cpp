// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The Archipelago client (ap_bridge.h): a thread that keeps a WebSocket to the server and runs the
// session (session.hpp) on what comes. The game side's calls only take the lock for a moment.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "ap_bridge.h"
#include "ap_ids.h"
#include "session.hpp"
#include "websocket.hpp"

namespace {

// The server's port when the setting names none (Archipelago's own).
constexpr int kDefaultPort = 38281;

// How long the thread waits for the server between its other work, and between tries.
constexpr int kPollMs = 50;
constexpr int kRetrySeconds = 5;

// Where to connect: the host, the port, and the schemes to try in turn.
struct Target {
    std::string host;
    int port = kDefaultPort;
    std::vector<bool> tls;  // each try's TLS or not
};

// "host", "host:port", "ws://host:port" or "wss://host:port" (a trailing "/" ignored). No scheme
// tries wss first, then ws, as Archipelago's own clients do.
Target parse_server(std::string text) {
    Target t;
    // Spaces around it are a typing slip.
    const auto first = text.find_first_not_of(" \t");
    const auto last = text.find_last_not_of(" \t/");
    text = first == std::string::npos ? std::string() : text.substr(first, last - first + 1);

    // The scheme, when there is one.
    if (text.rfind("wss://", 0) == 0) {
        t.tls = {true};
        text.erase(0, 6);
    } else if (text.rfind("ws://", 0) == 0) {
        t.tls = {false};
        text.erase(0, 5);
    } else {
        t.tls = {true, false};
    }

    const auto colon = text.rfind(':');

    // A port after the last colon (not inside an IPv6 address's brackets).
    if (colon != std::string::npos && text.find(']', colon) == std::string::npos) {
        t.port = std::atoi(text.c_str() + colon + 1);
        text.resize(colon);
    }

    // [::1] style: the brackets go.
    if (text.size() >= 2 && text.front() == '[' && text.back() == ']') {
        text = text.substr(1, text.size() - 2);
    }

    t.host = text;
    t.port = t.port > 0 && t.port < 65536 ? t.port : kDefaultPort;
    return t;
}

class Client {
public:
    explicit Client(const ap_config& c)
        : target_(parse_server(c.server != nullptr ? c.server : "")),
          session_(
              {AP_GAME,
               c.slot != nullptr ? c.slot : "",
               c.password != nullptr ? c.password : "",
               c.uuid != nullptr ? c.uuid : ""}
          ),
          book_path_(c.data_dir != nullptr && *c.data_dir != 0 ? std::string(c.data_dir) + "/save-slots.tsv" : ""),
          page_path_(store_path(c.data_dir, "received.json")),
          playthrough_path_(store_path(c.data_dir, "playthrough.json")),
          spoiler_dir_(spoiler_dir(c.spoiler_dir)) {
        read_book();
        thread_ = std::thread([this] { run(); });
    }

    ~Client() {
        running_ = false;
        wake_.notify_all();
        thread_.join();
    }

    int state() {
        std::lock_guard<std::mutex> lock(mutex_);

        if (session_.refused()) {
            return AP_STATE_REFUSED;
        }

        return session_.connected() ? AP_STATE_CONNECTED : AP_STATE_CONNECTING;
    }

    // The game side's requests, sent by the thread.
    void check(std::int64_t location) {
        std::lock_guard<std::mutex> lock(mutex_);
        session_.check(location, outbox_);
    }

    void goal() {
        std::lock_guard<std::mutex> lock(mutex_);
        session_.goal(outbox_);
    }

    void save_loaded(const std::int64_t* had, std::size_t n, int card_slot) {
        std::lock_guard<std::mutex> lock(mutex_);
        session_.save_loaded(std::vector<std::int64_t>(had, had + n), card_slot, outbox_);
        write_book();
    }

    void start_game(bool fresh) {
        std::lock_guard<std::mutex> lock(mutex_);
        session_.start_game(fresh, outbox_);
    }

    void save_written(int card_slot) {
        std::lock_guard<std::mutex> lock(mutex_);
        session_.save_written(card_slot);
        write_book();
    }

    void save_room(const char* data, std::size_t n) {
        std::string seed, slot;

        if (ap::Session::parse_room_text(std::string(data, n), seed, slot)) {
            std::lock_guard<std::mutex> lock(mutex_);
            session_.save_room(seed, slot);
        }
    }

    std::size_t game_room(char* out, std::size_t size) {
        std::string seed, slot;
        {
            std::lock_guard<std::mutex> lock(mutex_);

            if (!session_.game_room(seed, slot)) {
                return 0;
            }
        }

        const std::string text = ap::Session::room_text(seed, slot);

        if (out == nullptr || text.size() > size) {
            return 0;
        }

        std::memcpy(out, text.data(), text.size());
        return text.size();
    }

    std::size_t items(std::int64_t* out, std::size_t max, std::uint32_t* generation) {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto& list = session_.items();
        std::copy_n(list.begin(), std::min(max, list.size()), out);

        if (generation != nullptr) {
            *generation = session_.generation();
        }

        return list.size();
    }

    bool synced() {
        std::lock_guard<std::mutex> lock(mutex_);
        return session_.synced();
    }

    int starting_planet() {
        std::lock_guard<std::mutex> lock(mutex_);
        return session_.starting_planet();
    }

    int new_game_plus() {
        std::lock_guard<std::mutex> lock(mutex_);
        return session_.new_game_plus();
    }

    int shuffle_items() {
        std::lock_guard<std::mutex> lock(mutex_);
        return session_.shuffle_items();
    }

    int option(const char* name) {
        std::lock_guard<std::mutex> lock(mutex_);
        return session_.option(name);
    }

    std::int64_t order(const char* name, int index) {
        std::lock_guard<std::mutex> lock(mutex_);
        return session_.order(name, index);
    }

    int npc_infobots() {
        std::lock_guard<std::mutex> lock(mutex_);
        return session_.npc_infobots();
    }

    int shuffle_gold_weapons() {
        std::lock_guard<std::mutex> lock(mutex_);
        return session_.shuffle_gold_weapons();
    }

    bool message(std::string& out) {
        std::lock_guard<std::mutex> lock(mutex_);
        return session_.next_message(out);
    }

    bool location_presentation(std::int64_t location, std::int64_t& item, bool& same_game, std::string& out) {
        std::lock_guard<std::mutex> lock(mutex_);
        return session_.location_presentation(location, item, same_game, out);
    }

    bool location_hint(std::int64_t location, std::string& out) {
        std::lock_guard<std::mutex> lock(mutex_);
        return session_.location_hint(location, out);
    }

    bool location_item(std::int64_t location, std::int64_t& item, bool& own) {
        std::lock_guard<std::mutex> lock(mutex_);
        return session_.location_item(location, item, own);
    }

private:
    // Connects with each scheme in turn: true once one is open.
    bool connect() {
        std::string error;

        for (const bool tls : target_.tls) {
            if (socket_.open(target_.host, target_.port, tls, error)) {
                return true;
            }
        }

        std::lock_guard<std::mutex> lock(mutex_);

        // The same reason once, not every few seconds.
        if (error != last_error_) {
            session_.add_message("Archipelago: " + error);
            last_error_ = error;
        }

        return false;
    }

    void run() {
        // Until stopped: connect, talk, and after a drop wait and connect again.
        while (running_) {
            if (target_.host.empty()) {
                std::lock_guard<std::mutex> lock(mutex_);
                session_.add_message("Archipelago: no server set (the mod's Server setting)");
                break;
            }

            if (connect()) {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    session_.on_open();
                    outbox_.clear();
                    last_error_.clear();
                }

                talk();
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    session_.on_close();
                }
                write_page();  // shows the link down
                std::lock_guard<std::mutex> lock(mutex_);

                // A refusal is final until the settings change (the game's next start).
                if (session_.refused()) {
                    break;
                }

                session_.add_message("Archipelago: connection lost, trying again");
            }

            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait_for(lock, std::chrono::seconds(kRetrySeconds), [this] {
                return !running_.load();
            });
        }

        socket_.close();
    }

    // One connection's life: what comes is fed to the session, what it and the game side give is
    // sent.
    void talk() {
        while (running_ && socket_.is_open()) {
            std::vector<std::string> send;

            {
                std::lock_guard<std::mutex> lock(mutex_);
                send.swap(outbox_);
            }

            for (const std::string& text : send) {
                if (!socket_.send_text(text)) {
                    return;
                }
            }

            std::string text;
            const int got = socket_.receive(text, kPollMs);

            if (got < 0) {
                return;
            }

            if (got > 0) {
                std::lock_guard<std::mutex> lock(mutex_);
                session_.on_message(text, outbox_);
                write_book();

                if (session_.refused()) {
                    socket_.close();
                    return;
                }
            }

            write_page();
            write_playthrough();
        }
    }

    // A file of the page's store (ui/index.html reads "received" and "playthrough" with storeGet):
    // the launcher keeps a mod page's store in <data home>/mod-tools/<id>, beside the mod's own
    // <data home>/mod-data/<id> (launcher/core/src/mod_tools.rs). OPENRAC_MOD_TOOLS_DIR names the
    // folder outright (tests).
    static std::string store_path(const char* data_dir, const char* name) {
        namespace fs = std::filesystem;
        std::error_code error;
        fs::path dir;
        const char* own = std::getenv("OPENRAC_MOD_TOOLS_DIR");

        if (own != nullptr && *own != 0) {
            dir = fs::path(own);
        } else if (data_dir != nullptr && *data_dir != 0) {
            fs::path mine = fs::path(data_dir);
            if (!mine.has_filename()) {
                mine = mine.parent_path();  // a trailing separator
            }
            const fs::path home = mine.parent_path().parent_path();
            if (home.empty()) {
                return "";
            }
            dir = home / "mod-tools" / "archipelago";
        } else {
            return "";
        }

        fs::create_directories(dir, error);
        return (dir / name).string();
    }

    // The folder the room's spoiler is looked for in: the setting, else where an installed
    // Archipelago puts the games it makes (%PROGRAMDATA%\Archipelago\output); "" for none.
    static std::string spoiler_dir(const char* setting) {
        std::string dir = setting != nullptr ? setting : "";
        // Spaces and quotes around it are a pasting slip.
        const auto first = dir.find_first_not_of(" \t\"");
        const auto last = dir.find_last_not_of(" \t\"");
        dir = first == std::string::npos ? std::string() : dir.substr(first, last - first + 1);
        if (!dir.empty()) {
            return dir;
        }
#ifdef _WIN32
        const char* program_data = std::getenv("PROGRAMDATA");
        if (program_data != nullptr && *program_data != 0) {
            return (std::filesystem::path(program_data) / "Archipelago" / "output").string();
        }
#endif
        return "";
    }

    // Once a room: its spoiler looked for, as the Archipelago host leaves it (<output>/AP_<room>/
    // AP_<room>_Spoiler.txt, or the file beside the folder), and its Playthrough section stored
    // for the page, or that none was found and where it was looked for.
    void write_playthrough() {
        namespace fs = std::filesystem;
        if (playthrough_path_.empty()) {
            return;
        }

        std::string room;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            room = session_.room();
        }
        if (room.empty() || room == playthrough_room_) {
            return;
        }
        playthrough_room_ = room;

        std::string file, section;
        bool found = false;
        if (!spoiler_dir_.empty()) {
            const std::string name = "AP_" + room + "_Spoiler.txt";
            const fs::path dir(spoiler_dir_);
            for (const fs::path& candidate : {dir / ("AP_" + room) / name, dir / name}) {
                std::ifstream in(candidate, std::ios::binary);
                if (!in) {
                    continue;
                }
                std::ostringstream text;
                text << in.rdbuf();
                section = ap::playthrough_section(text.str());
                file = candidate.string();
                found = true;
                break;
            }
        }

        const std::string text = ap::playthrough_page(room, file, spoiler_dir_, found ? &section : nullptr);
        const std::string temporary = playthrough_path_ + ".part";
        {
            std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
            out << text;
            if (!out) {
                return;
            }
        }
        std::error_code error;
        fs::rename(temporary, playthrough_path_, error);
    }

    // The page's file written again when what it shows changed, through a file put in its place.
    // On the client's thread, never the game's: the JSON is made under the lock, written outside.
    void write_page() {
        if (page_path_.empty()) {
            return;
        }

        std::string text;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (session_.page_generation() == page_generation_) {
                return;
            }
            page_generation_ = session_.page_generation();
            text = session_.page();
        }

        if (text == page_text_) {
            return;
        }

        const std::string temporary = page_path_ + ".part";
        {
            std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
            out << text;
            if (!out) {
                return;
            }
        }

        std::error_code error;
        std::filesystem::rename(temporary, page_path_, error);
        if (!error) {
            page_text_ = std::move(text);
        }
    }

    // The book of which room's game each memory card slot holds (session.hpp), one line a slot:
    // "<slot>\t<seed name>\t<slot name>", in the mod's own folder. None without a folder.
    void read_book() {
        std::ifstream in(book_path_);
        std::string line;

        while (!book_path_.empty() && std::getline(in, line)) {
            std::istringstream fields(line);
            std::string slot, seed, name;

            if (std::getline(fields, slot, '\t') && std::getline(fields, seed, '\t')
                && std::getline(fields, name)) {
                session_.book().slots[std::atoi(slot.c_str())] = {seed, name};
            }
        }
    }

    // Under the lock: the book written again when it changed, through a file put in its place.
    void write_book() {
        auto& book = session_.book();

        if (!book.changed || book_path_.empty()) {
            return;
        }

        book.changed = false;
        const std::string temporary = book_path_ + ".new";
        {
            std::ofstream out(temporary, std::ios::trunc);

            for (const auto& [slot, room] : book.slots) {
                out << slot << '\t' << room.first << '\t' << room.second << '\n';
            }
        }
        std::remove(book_path_.c_str());
        std::rename(temporary.c_str(), book_path_.c_str());
    }

    Target target_;
    ap::WebSocket socket_;  // the thread's only
    std::mutex mutex_;      // guards the rest
    std::condition_variable wake_;
    ap::Session session_;
    std::vector<std::string> outbox_;
    std::string last_error_;
    std::atomic<bool> running_{true};
    std::string book_path_;
    std::string page_path_;            // the page's store file; "" for none
    std::uint32_t page_generation_ = 0;  // the session's when the page was last made
    std::string page_text_;            // what the file holds
    std::string playthrough_path_;     // the page's playthrough store file; "" for none
    std::string spoiler_dir_;          // where the room's spoiler is looked for; "" for nowhere
    std::string playthrough_room_;     // the room whose playthrough was last looked for
    std::thread thread_;  // last: started once the rest is made
};

std::unique_ptr<Client> g_client;

}  // namespace

extern "C" {

void ap_client_start(const ap_config* config) {
    g_client.reset();
    g_client = std::make_unique<Client>(*config);
}

void ap_client_stop(void) {
    g_client.reset();
}

int ap_client_state(void) {
    return g_client != nullptr ? g_client->state() : AP_STATE_OFF;
}

void ap_client_check(int64_t location) {
    if (g_client != nullptr) {
        g_client->check(location);
    }
}

void ap_client_goal(void) {
    if (g_client != nullptr) {
        g_client->goal();
    }
}

void ap_client_save_loaded(const int64_t* had, size_t n, int card_slot) {
    if (g_client != nullptr) {
        g_client->save_loaded(had, n, card_slot);
    }
}

void ap_client_start_game(int fresh) {
    if (g_client != nullptr) g_client->start_game(fresh != 0);
}

void ap_client_save_written(int card_slot) {
    if (g_client != nullptr) {
        g_client->save_written(card_slot);
    }
}

void ap_client_save_room(const void* data, size_t n) {
    if (g_client != nullptr && data != nullptr && n > 0) {
        g_client->save_room(static_cast<const char*>(data), n);
    }
}

size_t ap_client_game_room(char* out, size_t size) {
    return g_client != nullptr ? g_client->game_room(out, size) : 0;
}

size_t ap_client_items(int64_t* out, size_t max, uint32_t* generation) {
    if (g_client == nullptr) {
        if (generation != nullptr) {
            *generation = 0;
        }

        return 0;
    }

    return g_client->items(out, max, generation);
}

int ap_client_synced(void) {
    return g_client != nullptr && g_client->synced();
}

int ap_client_starting_planet(void) {
    return g_client != nullptr ? g_client->starting_planet() : -1;
}

int ap_client_new_game_plus(void) {
    return g_client != nullptr ? g_client->new_game_plus() : -1;
}

int ap_client_shuffle_items(void) { return g_client ? g_client->shuffle_items() : -1; }
int ap_client_option(const char* name) { return g_client && name ? g_client->option(name) : -1; }
int64_t ap_client_order(const char* name, int index) { return g_client && name ? g_client->order(name, index) : -1; }

int ap_client_npc_infobots(void) { return g_client ? g_client->npc_infobots() : -1; }

int ap_client_shuffle_gold_weapons(void) {
    return g_client != nullptr ? g_client->shuffle_gold_weapons() : -1;
}

int ap_client_message(char* out, size_t size) {
    std::string line;

    if (g_client == nullptr || size == 0 || !g_client->message(line)) {
        return 0;
    }

    const std::size_t n = std::min(line.size(), size - 1);
    std::memcpy(out, line.data(), n);
    out[n] = 0;
    return 1;
}

int ap_client_location_presentation(int64_t location, int64_t* item, int* same_game, char* out, size_t size) {
    if (!g_client || !item || !same_game || !out || !size) return 0;
    bool same = false;
    std::string label;
    if (!g_client->location_presentation(location, *item, same, label)) return 0;
    *same_game = same;
    std::snprintf(out, size, "%s", label.c_str());
    return 1;
}

int ap_client_location_hint(int64_t location, char* out, size_t size) {
    std::string text;
    if (!g_client || !size || !g_client->location_hint(location, text)) return 0;
    const size_t n = std::min(text.size(), size - 1);
    std::memcpy(out, text.data(), n);
    out[n] = 0;
    return 1;
}

int ap_client_location_item(int64_t location, int64_t* item, int* own) {
    std::int64_t i = -1;
    bool o = false;

    if (g_client == nullptr || !g_client->location_item(location, i, o)) {
        return 0;
    }

    *item = i;
    *own = o ? 1 : 0;
    return 1;
}

}  // extern "C"
