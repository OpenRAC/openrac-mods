// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The client's parts without a network: the WebSocket's frames and handshake key, the ids, and
// the protocol session fed the server's packets. The WebSocket's waiting, on the loopback.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include <mbedtls/net_sockets.h>

#include "ap_ids.h"
#include "ap_gold_weapons.h"
#include "ap_acquisition_rules.h"
#include "ap_npc_infobots.h"
#include "panda_world.hpp"
#include "session.hpp"
#include "websocket.hpp"

#include <miniz.h>

#include <nlohmann/json.hpp>

namespace {

int g_failures = 0;

void expect(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}

using nlohmann::json;

// The command of each message sent, in order.
std::vector<std::string> commands(const std::vector<std::string>& out) {
    std::vector<std::string> cmds;

    for (const std::string& m : out) {
        for (const json& p : json::parse(m)) {
            cmds.push_back(p.at("cmd").get<std::string>());
        }
    }

    return cmds;
}

void test_websocket() {
    // RFC 6455's own example of the accept value.
    const std::string accept = ap::ws::accept_for("dGhlIHNhbXBsZSBub25jZQ==");
    expect(accept == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=", "the handshake's accept value");

    if (accept != "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=") {
        std::printf("  got %s\n", accept.c_str());
    }
    const unsigned char hi[] = {'h', 'i'};
    expect(ap::ws::base64(hi, 2) == "aGk=", "base64 of two bytes");

    // A frame of each length class reads back, masked, and a half frame waits.
    for (std::size_t n : {std::size_t(5), std::size_t(300), std::size_t(70000)}) {
        const std::uint8_t mask[4] = {1, 2, 3, 4};
        const std::string text(n, 'x');
        std::string buffer = ap::ws::encode(ap::ws::kText, text, mask);
        std::string half = buffer.substr(0, buffer.size() / 2);
        ap::ws::Opcode op;
        bool fin = false, bad = false;
        std::string payload;
        expect(!ap::ws::decode(half, op, fin, payload, bad) && !bad, "half a frame waits");
        expect(ap::ws::decode(buffer, op, fin, payload, bad), "a whole frame reads");
        expect(op == ap::ws::kText && fin && payload == text && buffer.empty(), "the frame's text");
    }
}

// A server's ping with nothing after it (Archipelago's pings every 20 seconds): receive must come
// back in its time, or what waits to be sent waits for the server's next message.
void test_ping_leaves_receive() {
    mbedtls_net_context listener, peer;
    mbedtls_net_init(&listener);
    mbedtls_net_init(&peer);
    int port = 38290;

    // A free port on the loopback.
    while (port < 38390
           && mbedtls_net_bind(&listener, "127.0.0.1", std::to_string(port).c_str(), MBEDTLS_NET_PROTO_TCP)
                  != 0) {
        ++port;
    }

    expect(port < 38390, "a loopback port to listen on");

    std::thread server([&] {
        std::string request;
        unsigned char chunk[2048];

        if (mbedtls_net_accept(&listener, &peer, nullptr, 0, nullptr) != 0) {
            return;
        }

        // The request, then the reply with the accept value of its key.
        while (request.find("\r\n\r\n") == std::string::npos) {
            const int got = mbedtls_net_recv(&peer, chunk, sizeof chunk);

            if (got <= 0) {
                return;
            }

            request.append(reinterpret_cast<char*>(chunk), std::size_t(got));
        }

        const std::string name = "Sec-WebSocket-Key: ";
        const std::size_t at = request.find(name) + name.size();
        const std::string key = request.substr(at, request.find("\r\n", at) - at);
        const std::string reply =
            "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Accept: "
            + ap::ws::accept_for(key) + "\r\n\r\n";
        const unsigned char ping[] = {0x89, 0x00};
        const unsigned char hi[] = {0x81, 0x02, 'h', 'i'};
        mbedtls_net_send(&peer, reinterpret_cast<const unsigned char*>(reply.data()), reply.size());
        mbedtls_net_send(&peer, ping, sizeof ping);

        // Long after the client's wait; a client stuck in its read is only let go by this.
        std::this_thread::sleep_for(std::chrono::seconds(2));
        mbedtls_net_send(&peer, hi, sizeof hi);
    });

    ap::WebSocket socket;
    std::string error, text;
    expect(socket.open("127.0.0.1", port, false, error), "the loopback's handshake");

    const auto start = std::chrono::steady_clock::now();
    int got = socket.receive(text, 50);
    const auto waited = std::chrono::steady_clock::now() - start;
    expect(got == 0, "a ping alone is no message");
    expect(waited < std::chrono::seconds(1), "a ping alone does not hold receive past its time");

    // The message still comes.
    for (int i = 0; i < 100 && got == 0; ++i) {
        got = socket.receive(text, 50);
    }

    expect(got == 1 && text == "hi", "the message after the ping");
    socket.close();
    server.join();
    mbedtls_net_free(&peer);
    mbedtls_net_free(&listener);
}

// A sender's permessage-deflate: raw deflate, a sync flush, its last four bytes off. One
// compressor for every message: the window is kept from one to the next (context takeover).
struct Deflater {
    tdefl_compressor c;
    Deflater() { tdefl_init(&c, nullptr, nullptr, TDEFL_DEFAULT_MAX_PROBES); }

    std::string message(const std::string& text) {
        std::string out(text.size() + 64, '\0');
        std::size_t in_n = text.size(), out_n = out.size();
        tdefl_compress(&c, text.data(), &in_n, &out[0], &out_n, TDEFL_SYNC_FLUSH);
        out.resize(out_n);
        return out.substr(0, out.size() - 4);
    }
};

void test_inflate() {
    Deflater d;
    ap::ws::Inflater inflater;
    const std::string first = R"([{"cmd":"PrintJSON","data":[{"text":"Ratchet found a Swingshot"}]}])";
    const std::string second = R"([{"cmd":"PrintJSON","data":[{"text":"Ratchet found a Hoverboard"}]}])";
    std::string out;
    expect(inflater.inflate(d.message(first), out, 1 << 20) && out == first, "a compressed message");
    out.clear();
    // The second refers back into the first's bytes.
    expect(inflater.inflate(d.message(second), out, 1 << 20) && out == second, "with the window kept");
    out.clear();
    expect(!inflater.inflate(d.message(std::string(4096, 'x')), out, 100), "past the most bytes");
    out.clear();
    expect(!inflater.inflate("\xff\xff\xff", out, 1 << 20), "a broken stream");
}

void test_ids() {
    const rando_reward swing = {REWARD_ITEM, ITEM_SWINGSHOT};
    const rando_reward kerwan = {REWARD_PLANET, LEVEL_KERWAN};
    expect(
        ap_reward_of(ap_item_id(swing)).kind == REWARD_ITEM
            && ap_reward_of(ap_item_id(swing)).value == ITEM_SWINGSHOT,
        "an item's id reads back"
    );
    expect(
        ap_reward_of(ap_item_id(kerwan)).kind == REWARD_PLANET
            && ap_reward_of(ap_item_id(kerwan)).value == LEVEL_KERWAN,
        "a planet's id reads back"
    );
    for (int i = 0; i < AP_GOLD_WEAPON_COUNT; ++i) {
        int base = k_ap_gold_bases[i];
        expect(ap_gold_weapon_base(AP_BASE + AP_GOLD_WEAPON_OFFSET + base) == base, "gold item id maps to its base weapon");
        expect(ap_gold_case_id(base) == INT64_C(0x52550000) + base, "gold case ids match the APWorld");
    }
    expect(ap_gold_weapon_base(AP_BASE + AP_GOLD_WEAPON_OFFSET + ITEM_RYNO) == -1, "no fabricated Gold RYNO");
    expect(ap_reward_of(12345).kind == REWARD_NONE, "another game's id is none");
}

void test_session() {
    ap::Session s({AP_GAME, "Ratchet", "pw", "uuid"});
    std::vector<std::string> out;
    s.on_open();

    // A check before the connection waits for it.
    s.check(AP_BASE + 0x10001, out);
    expect(out.empty(), "a check waits for the connection");

    // RoomInfo: the data package and the connection asked for.
    s.on_message(R"([{"cmd":"RoomInfo","games":["Ratchet & Clank","Other"]}])", out);
    const auto cmds = commands(out);
    expect(
        cmds.size() == 2 && cmds[0] == "GetDataPackage" && cmds[1] == "Connect",
        "RoomInfo asks for the data package and connects"
    );
    const json connect = json::parse(out[1])[0];
    expect(connect.at("slot_data") == true, "request YAML slot settings");
    expect(
        connect.at("name") == "Ratchet" && connect.at("password") == "pw"
            && connect.at("game") == AP_GAME && connect.at("items_handling") == 7,
        "the Connect packet"
    );
    out.clear();

    // The names, then the connection: the scouts and the waiting check are sent.
    s.on_message(
        R"([{"cmd":"DataPackage","data":{"games":{"Other":{"item_name_to_id":{"Sword":7},
        "location_name_to_id":{"Chest":9}},"Ratchet & Clank":{"item_name_to_id":{"Swingshot":1380122636},
        "location_name_to_id":{}}}}}])",
        out
    );
    s.on_message(
        R"([{"cmd":"Connected","team":0,"slot":1,
        "players":[{"team":0,"slot":1,"alias":"Ratchet","name":"Ratchet"},{"team":0,"slot":2,"alias":"Link","name":"Link"}],
        "slot_info":{"1":{"name":"Ratchet","game":"Ratchet & Clank","type":1},"2":{"name":"Link","game":"Other","type":1}},
        "missing_locations":[1380122625,1380122626],"checked_locations":[]},
        {"cmd":"ReceivedItems","index":0,"items":[{"item":1380122636,"location":9,"player":2,"flags":1}]}])",
        out
    );
    const auto sent = commands(out);
    expect(s.connected() && s.synced(), "connected");
    expect(
        sent.size() == 2 && sent[0] == "LocationScouts" && sent[1] == "LocationChecks",
        "scouts and the waiting check go out"
    );
    expect(s.items().size() == 1 && s.items()[0] == 1380122636, "the item received");
    out.clear();

    // An item in step adds; one out of step asks for a sync.
    s.on_message(
        R"([{"cmd":"ReceivedItems","index":1,"items":[{"item":1380122637,"location":1,"player":1,"flags":0}]}])",
        out
    );
    expect(s.items().size() == 2 && out.empty(), "the next item adds");
    s.on_message(R"([{"cmd":"ReceivedItems","index":5,"items":[]}])", out);
    expect(
        commands(out) == std::vector<std::string>{"Sync"} && s.items().size() == 2,
        "out of step: Sync"
    );
    out.clear();

    // A scout's answer; then a line of this slot's, its ids named.
    s.on_message(
        R"([{"cmd":"LocationInfo","locations":[{"item":7,"location":1380122625,"player":2,"flags":1}]}])",
        out
    );
    std::string preview;
    expect(s.location_hint(1380122625, preview) && preview == "Sword for Link", "purchase preview names the scouted reward and recipient");
    s.on_message(
        R"([{"cmd":"LocationInfo","locations":[{"item":1380122636,"location":1380122626,"player":1,"flags":1}]}])",
        out
    );
    expect(
        s.location_hint(1380122626, preview) && preview == "Swingshot",
        "local purchase reward omits the local player name"
    );
    std::int64_t visual_item = -1;
    bool same_game = true;
    expect(s.location_presentation(1380122625, visual_item, same_game, preview)
        && !same_game && visual_item == 7 && preview == "Sword for Link",
        "foreign-game rewards retain their names and request the fallback model");
    s.on_message(R"([{"cmd":"LocationInfo","locations":[{"item":1380123136,"location":8,"player":1,"flags":0}]}])", out);
    expect(s.location_presentation(8, visual_item, same_game, preview) && same_game,
        "our rewards use Ratchet models even before the player data arrives");

    std::int64_t item = 0;
    bool own = true;
    expect(s.location_item(1380122625, item, own) && item == 7 && !own, "the scouted location");
    s.on_message(
        R"([{"cmd":"PrintJSON","type":"ItemSend","receiving":2,"item":{"item":7,"location":1380122625,"player":1,"flags":1},
        "data":[{"type":"player_id","text":"1"},{"text":" sent "},{"type":"item_id","text":"7","player":2},
        {"text":" to "},{"type":"player_id","text":"2"}]}])",
        out
    );
    std::string line;
    s.next_message(line);  // "connected as"
    expect(s.next_message(line) && line == "You sent Sword to Link", "the line rendered");

    // Another slot's line is not shown.
    s.on_message(
        R"([{"cmd":"PrintJSON","type":"ItemSend","receiving":3,"item":{"item":7,"location":1,"player":4,"flags":1},"data":[{"text":"x"}]}])",
        out
    );
    expect(!s.next_message(line), "another slot's line is not shown");

    // The page: the room, each item received with its sender and place, each location's reward.
    {
        const std::uint32_t before = s.page_generation();
        s.on_message(R"([{"cmd":"RoomUpdate","checked_locations":[1380122625]}])", out);
        expect(s.page_generation() != before, "a packet changes the page's generation");
        const json page = json::parse(s.page());
        expect(page.at("version") == 1 && page.at("slot") == "Ratchet" && page.at("connected") == true,
               "the page names the slot");
        const json& got = page.at("received");
        expect(got.size() == 2, "the page lists both items received");
        expect(got[0].at("n") == 1 && got[0].at("item") == "Swingshot" && got[0].at("from") == "Link"
                   && got[0].at("where") == "Chest",
               "an item from another world names its sender and place");
        expect(got[1].at("from") == "you" && got[1].at("item") == "item 1380122637",
               "an item from this world is from you");
        const json& places = page.at("locations");
        expect(places.size() == 2, "the page lists the slot's locations");
        expect(places[0].at("item") == "Sword" && places[0].at("for") == "Link"
                   && places[0].at("checked") == true,
               "a location holding another's item, checked");
        expect(places[1].at("item") == "Swingshot" && !places[1].contains("for")
                   && places[1].at("checked") == false,
               "a location holding this slot's item, not checked");
    }

    // The goal; a refusal stops it.
    s.goal(out);
    expect(commands(out) == std::vector<std::string>{"StatusUpdate"}, "the goal");
    s.on_message(R"([{"cmd":"ConnectionRefused","errors":["InvalidSlot"]}])", out);
    expect(s.refused() && s.refusal() == "InvalidSlot", "the refusal");
}

// A connection with these checked locations, and the server's whole item list.
void connect(
    ap::Session& s, const char* checked, std::vector<std::string>& out, const char* seed = "seed-b"
) {
    s.on_open();
    s.on_message(std::string(R"([{"cmd":"RoomInfo","games":[],"seed_name":")") + seed + "\"}]", out);
    s.on_message(
        std::string(R"([{"cmd":"Connected","team":0,"slot":1,"players":[],"slot_info":{},"missing_locations":[],)")
            + R"("checked_locations":)" + checked + "}]",
        out
    );
}

void test_save() {
    std::vector<std::string> out;

    // A skill point in a room without them is no check and no sign of another seed; in a room
    // with them it is sent. (1,2 are the room's; the skill id is either unknown or missing.)
    for (const std::int64_t skill : {ap_skill_location_id(1, 0), ap_npc_id(0)}) {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        connect(s, "[1,2]", out);
        out.clear();
        s.save_loaded({1, skill}, -1, out);
        expect(!s.foreign_save(), "a skill point's flag in a room without them: not another seed");
        for (const std::string& sent : out) {
            expect(sent.find(std::to_string(skill)) == std::string::npos, "and it is not sent");
        }

        ap::Session on({AP_GAME, "Ratchet", "", "uuid"});
        on.on_open();
        out.clear();
        on.on_message(R"([{"cmd":"RoomInfo","seed_name":"seed-a"}])", out);
        on.on_message(
            "[{\"cmd\":\"Connected\",\"slot\":1,\"team\":0,\"checked_locations\":[1],\"missing_locations\":["
                + std::to_string(skill) + "]}]",
            out
        );
        out.clear();
        on.save_loaded({1, skill}, -1, out);
        expect(commands(out) == std::vector<std::string>{"LocationChecks"}, "a skill point sent");
    }

    // The save's checks are the server's and more: play while offline, sent.
    {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        connect(s, "[1,2]", out);
        out.clear();
        s.save_loaded({1, 2, 3}, -1, out);
        expect(!s.foreign_save() && commands(out) == std::vector<std::string>{"LocationChecks"}, "offline play is sent");
    }

    // Another seed's save: checks the server never saw, and some it saw missing. Not sent, nor
    // what is played on it.
    {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        s.save_loaded({5, 6}, -1, out);
        connect(s, "[1,2]", out);
        out.clear();
        expect(s.foreign_save(), "another seed's save is seen");
        s.check(7, out);
        expect(out.empty(), "nothing of it is sent");

        // A new game: its checks go again.
        s.save_loaded({}, -1, out);
        s.check(8, out);
        expect(!s.foreign_save() && commands(out) == std::vector<std::string>{"LocationChecks"}, "a new game is sent");
    }

    // A reconnection keeps the items until the server sends them again.
    {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        connect(s, "[]", out);
        s.on_message(R"([{"cmd":"ReceivedItems","index":0,"items":[{"item":5,"location":1,"player":1,"flags":0}]}])", out);
        connect(s, "[]", out);
        expect(s.items().size() == 1, "the items stay across a reconnection");
    }

    // The book: a slot that holds another room's game is that room's, whatever its checks; one of
    // this room's is sent, whatever they are; a save written binds its slot.
    {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        s.book().slots[2] = {"seed-a", "Ratchet"};
        s.book().slots[3] = {"seed-b", "Ratchet"};
        connect(s, "[]", out);
        out.clear();
        s.save_loaded({5, 6}, 2, out);
        expect(s.foreign_save() && out.empty(), "a slot of another room's");
        s.save_loaded({1, 2}, 3, out);
        expect(!s.foreign_save() && commands(out) == std::vector<std::string>{"LocationChecks"}, "a slot of this room's");
        s.save_written(2);
        expect(s.book().slots[2].first == "seed-b" && s.book().changed, "a save written binds its slot");
        s.book().changed = false;
        out.clear();
        s.save_loaded({7}, 2, out);
        expect(!s.foreign_save(), "the slot saved into is this room's now");
    }

    // A slot not in the book: the checks decide, then the slot is booked for this room.
    {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        connect(s, "[1,2]", out);
        s.save_loaded({1, 2, 3}, 4, out);
        expect(s.book().slots.count(4) == 1 && s.book().slots[4].first == "seed-b", "booked after its checks");
    }

    // A save written before the room is known is booked on the connection.
    {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        s.save_written(1);
        s.save_loaded({}, -1, out);
        expect(s.book().slots.empty(), "no room yet");
        connect(s, "[]", out);
        expect(s.book().slots.count(1) == 1, "booked on the connection");
    }

    // Reusing slot 5 is trusted only after NewGameInit, and committed only on success.
    {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        s.book().slots[4] = {"old-seed", "Ratchet"};
        connect(s, "[1,2]", out);
        out.clear();
        s.save_loaded({9}, 4, out);
        s.save_written(4);
        expect(s.foreign_save() && s.book().slots[4].first == "old-seed", "saving a foreign loaded game cannot rebind it");
        s.start_game(true, out);
        s.save_loaded({}, 4, out);
        expect(!s.foreign_save(), "a real new game may reuse an occupied slot");
        expect(s.book().slots[4].first == "old-seed" && !s.book().changed, "cancelled overwrite retains the old association");
        s.start_game(false, out);
        s.save_loaded({}, 4, out);
        expect(s.foreign_save(), "loading after a cancelled new game restores seed protection");
        s.start_game(true, out);
        s.save_loaded({}, 4, out);
        s.check(3, out);
        s.goal(out);
        s.save_written(4);
        expect(s.book().slots[4].first == "seed-b" && s.book().changed, "successful overwrite replaces the slot association");
        s.start_game(false, out);
        expect(out.empty(), "starting another game drops unsent checks and goal");
        s.save_loaded({3}, 4, out);
        expect(!s.foreign_save(), "overwritten slot reloads under its new seed");
    }
    {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        s.book().slots[4] = {"old-seed", "Ratchet"};
        s.start_game(true, out);
        s.save_loaded({}, 4, out);
        s.save_written(4);
        expect(s.book().slots[4].first == "old-seed", "offline overwrite waits for the room identity");
        connect(s, "[]", out);
        expect(!s.foreign_save() && s.book().slots[4].first == "seed-b", "offline new game binds after connecting");
    }

    // The save's own data names its room, and outranks the book: a save of this room's is this
    // room's in a slot the book gives another room (copied in, or written unseen), and another
    // room's save is foreign in a slot the book gives this room.
    {
        std::string seed, slot;
        expect(ap::Session::parse_room_text(ap::Session::room_text("seed-b", "Rat\tchet\""), seed, slot)
                   && seed == "seed-b" && slot == "Rat\tchet\"",
            "a room's text reads back");
        expect(!ap::Session::parse_room_text("", seed, slot) && !ap::Session::parse_room_text("{}", seed, slot)
                   && !ap::Session::parse_room_text("not json", seed, slot)
                   && !ap::Session::parse_room_text(R"({"seed":"","slot":"x"})", seed, slot),
            "text naming no room is none");

        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        s.book().slots[0] = {"old-seed", "Ratchet"};
        s.book().slots[1] = {"seed-b", "Ratchet"};
        connect(s, "[1]", out);
        out.clear();

        s.start_game(false, out);
        s.save_room("seed-b", "Ratchet");
        s.save_loaded({1, 2}, 0, out);
        expect(!s.foreign_save() && commands(out) == std::vector<std::string>{"LocationChecks"},
            "this room's save in a slot the book gives another room");
        expect(s.book().slots[0].first == "seed-b", "the book follows the save's word");
        out.clear();

        s.start_game(false, out);
        s.save_room("old-seed", "Ratchet");
        s.save_loaded({1}, 1, out);
        expect(s.foreign_save() && out.empty(), "another room's save in a slot the book gives this room");
        expect(!s.game_room(seed, slot), "another room's game is not marked this room's");

        s.start_game(false, out);
        s.save_room("seed-b", "Clank");
        s.save_loaded({1}, 1, out);
        expect(s.foreign_save(), "another player's save of the same seed");

        // start_game forgets the last save's room: the book decides again.
        s.start_game(false, out);
        s.save_loaded({1}, 1, out);
        expect(!s.foreign_save(), "a save without data is judged by the book");
    }

    // The game's room for its saves: known once connected and judged this room's, or new.
    {
        std::string seed, slot;
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        s.start_game(true, out);
        expect(!s.game_room(seed, slot), "not before the room is known");
        connect(s, "[]", out);
        expect(s.game_room(seed, slot) && seed == "seed-b" && slot == "Ratchet", "a new game is this room's");

        s.start_game(false, out);
        expect(!s.game_room(seed, slot), "a loaded save not judged yet");
        s.save_room("seed-b", "Ratchet");
        s.save_loaded({}, 3, out);
        expect(s.game_room(seed, slot) && seed == "seed-b", "a loaded save judged this room's");
        s.on_close();
        expect(!s.game_room(seed, slot), "not while disconnected");
    }

    // A known data package is not asked for again.
    {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        out.clear();
        s.on_message(R"([{"cmd":"DataPackage","data":{"games":{"G":{"checksum":"abc","item_name_to_id":{},"location_name_to_id":{}}}}}])", out);
        s.on_message(R"([{"cmd":"RoomInfo","games":["G"],"datapackage_checksums":{"G":"abc"}}])", out);
        expect(commands(out) == std::vector<std::string>{"Connect"}, "a cached data package");
    }
}

void test_starting_planet() {
    std::vector<std::string> out;
    for (const json value : {json(0), json(1), json(10), json(17), json(18), json(-1), json(true), json("3"), json(nullptr)}) {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        expect(s.starting_planet() == -1, "start unknown before connection");
        s.on_open();
        s.on_message(json::array({{{"cmd", "Connected"}, {"slot_data", {{"starting_planet", value}}}}}).dump(), out);
        expect(s.starting_planet() == -1, "start withheld until save judgment");
        s.save_loaded({}, -1, out);
        const int expected = value.is_number_integer() && value > 0 && value < 18 ? value.get<int>() : 0;
        expect(s.starting_planet() == expected, "validated planet from slot data");
        s.on_close(); expect(s.starting_planet() == -1, "disconnected start withheld");
        s.on_open(); s.on_message(R"([{"cmd":"Connected"}])", out);
        expect(s.starting_planet() == 0, "older slots retain Veldin on reconnect");
    }
    ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
    s.book().slots[2] = {"other-seed", "Ratchet"}; s.save_loaded({}, 2, out);
    s.on_message(R"([{"cmd":"RoomInfo","seed_name":"this-seed"},{"cmd":"Connected","slot_data":{"starting_planet":3}}])",out);
    expect(s.foreign_save() && s.starting_planet() == -1, "foreign saves never redirected");
}

// The last packet sent with this command, null when none was.
json last_packet(const std::vector<std::string>& out, const char* cmd) {
    json found;
    for (const std::string& m : out) {
        for (const json& p : json::parse(m)) {
            if (p.at("cmd") == cmd) found = p;
        }
    }
    return found;
}

// Panda291's world: its 134 locations each one of this mod's, and a room of theirs played.
void test_panda() {
    namespace panda = ap::panda;
    std::vector<std::int64_t> seen;
    for (int theirs = 1; theirs <= 134; ++theirs) {
        const std::int64_t ours = panda::location_in(theirs);
        expect(ours >= 0, "each of Panda291's locations is one of ours");
        expect(panda::location_out(ours) == theirs, "and back");
        expect(std::find(seen.begin(), seen.end(), ours) == seen.end(), "no two the same");
        seen.push_back(ours);
    }
    expect(panda::kLocationCount == 134, "134 locations");
    expect(panda::location_in(135) == -1 && panda::location_in(0) == -1, "no more");
    const std::int64_t start = panda::loc(LOC_START, LEVEL_VELDIN, ITEM_BOMB_GLOVE);
    const std::int64_t trespasser = panda::loc(LOC_GIVE, LEVEL_ARIDIA, ITEM_TRESPASSER);
    expect(panda::location_out(start) == -1, "no location for the starting Bomb Glove");
    expect(panda::location_out(panda::loc(LOC_GOLD, LEVEL_OLTANIS, 0)) == 78, "Oltanis's first slot: All Objectives");
    expect(panda::location_out(ap_skill_location_id(LEVEL_VELDIN2, 0x1D)) == 134, "Going Commando");
    expect(panda::location_out(ap_npc_id(ap_npc_index(LEVEL_NOVALIS, LEVEL_ARIDIA))) == 1, "the plumber");
    expect(panda::location_out(ap_gold_case_id(ITEM_BOMB_GLOVE)) == 95, "the gold Bomb Glove");

    // Their items.
    expect(panda::item_in(28) == AP_BASE + ITEM_MAGNEBOOTS, "an item");
    expect(panda::item_in(49) == AP_BASE + AP_SPECIAL_OFFSET + SPECIAL_RARITANIUM, "Raritanium");
    expect(panda::item_in(85) == AP_PROGRESSIVE_WEAPON + ITEM_BLASTER, "a progressive weapon");
    expect(panda::item_in(80) == AP_PROGRESSIVE_PACK && panda::item_in(95) == AP_PROGRESSIVE_NANOTECH, "progressive items");
    expect(panda::item_in(103) == AP_BASE + AP_PLANET_OFFSET + LEVEL_KERWAN, "a planet");
    expect(panda::item_in(118) == AP_BASE + AP_PLANET_OFFSET + LEVEL_VELDIN2, "Veldin again");
    expect(panda::item_in(269) == AP_BASE + AP_GOLD_BOLT_OFFSET, "a gold bolt pack");
    expect(panda::item_in(319) == AP_BASE + AP_GOLD_WEAPON_OFFSET + ITEM_TESLA_CLAW, "a gold weapon");
    expect(panda::item_in(302) == AP_BOLT_PACK && panda::item_in(410) == AP_BOLT_PACK, "bolt packs");
    expect(panda::item_in(200) == panda::kNoItem && panda::item_in(8) == panda::kNoItem, "nothing here");

    // A room of theirs: connected as their game, the ids turned at the edges.
    std::vector<std::string> out;
    ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
    s.on_open();
    s.check(trespasser, out);  // made before the connection
    s.on_message(R"([{"cmd":"RoomInfo","games":["Ratchet and Clank","Archipelago"],"seed_name":"p"}])", out);
    expect(last_packet(out, "Connect").at("game") == panda::kGame && s.panda(), "connected as Panda291's world");
    out.clear();
    s.on_message(json::array({{{"cmd", "Connected"}, {"team", 0}, {"slot", 1}, {"players", json::array()},
                               {"slot_info", {{"1", {{"name", "Ratchet"}, {"game", panda::kGame}}}}},
                               {"missing_locations", {8, 105}}, {"checked_locations", {4}},
                               {"slot_data", {{"starting_planet", 103}, {"progressive_packs_order", {4, 2, 3}},
                                              {"pack_size_bolts", 1000}}}}}).dump(), out);
    s.save_loaded({start, panda::loc(LOC_GOLD, LEVEL_NOVALIS, 0)}, -1, out);
    expect(!s.foreign_save(), "the starting Bomb Glove is no sign of another seed");
    expect(s.starting_planet() == LEVEL_KERWAN, "their starting planet, as a level");
    expect(s.order("pack_order", 0) == AP_BASE + ITEM_HYDRO_PACK, "their pack order, as our items");
    expect(s.npc_infobots() == 1 && s.shuffle_gold_weapons() == 1 && s.shuffle_items() == 1, "their pools' locations");
    expect(s.option("pack_size_bolts") == 1000, "their bolt pack size");
    expect(last_packet(out, "LocationScouts").at("locations") == json({8, 105, 4}), "scouts their ids");
    expect(commands(out) == std::vector<std::string>({"LocationScouts", "LocationChecks", "LocationChecks"})
           && json::parse(out[1])[0].at("locations") == json({8}) && json::parse(out[2])[0].at("locations") == json({4}),
           "the early check and the save's, as theirs; the start none");
    out.clear();
    s.on_message(R"([{"cmd":"ReceivedItems","index":0,"items":[{"item":28,"location":-2,"player":0},)"
                 R"({"item":265,"location":9,"player":1},{"item":200,"location":10,"player":1}]},)"
                 R"({"cmd":"LocationInfo","locations":[{"item":12,"location":8,"player":1}]}])", out);
    expect(s.items() == std::vector<std::int64_t>({AP_BASE + ITEM_MAGNEBOOTS, AP_BASE + AP_GOLD_BOLT_OFFSET, -1}),
           "the items, as ours");
    std::int64_t item = 0;
    bool own = false;
    expect(s.location_item(trespasser, item, own) && own && item == AP_BASE + ITEM_SWINGSHOT, "a scouted place, as ours");
    s.check(start, out);
    s.check(panda::loc(LOC_GOLD, LEVEL_KERWAN, 1), out);
    expect(last_packet(out, "LocationChecks").at("locations") == json({20}), "checks as theirs, the start none");

    // A room with both worlds: this mod's first, theirs when the server says the game is not it.
    ap::Session both({AP_GAME, "Ratchet", "", "uuid"});
    out.clear();
    both.on_open();
    both.on_message(R"([{"cmd":"RoomInfo","games":["Ratchet & Clank","Ratchet and Clank"],"seed_name":"b"}])", out);
    expect(last_packet(out, "Connect").at("game") == AP_GAME && !both.panda(), "this mod's world first");
    out.clear();
    both.on_message(R"([{"cmd":"ConnectionRefused","errors":["InvalidGame"]}])", out);
    expect(last_packet(out, "Connect").at("game") == panda::kGame && !both.refused(), "then theirs");
    out.clear();
    both.on_message(R"([{"cmd":"ConnectionRefused","errors":["InvalidGame"]}])", out);
    expect(both.refused() && out.empty(), "refused by both: no more tries");
}

void test_new_game_plus() {
    std::vector<std::string> out;
    for (const json value : {json(true), json(1), json(false), json(0), json("true"), json(2), json(nullptr)}) {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        expect(s.new_game_plus() == -1, "mode unknown before connecting");
        s.on_open();
        s.on_message(json::array({{{"cmd", "Connected"}, {"slot_data", {{"start_in_new_game_plus", value}}}}}).dump(), out);
        expect(s.new_game_plus() == -1, "mode withheld before save judgment");
        s.save_loaded({}, -1, out);
        const bool enabled = value == json(true) || value == json(1);
        expect(s.new_game_plus() == int(enabled), "only true or one enables New Game+");
        s.on_close();
        expect(s.new_game_plus() == -1, "no mode applied while disconnected");
        s.on_open();
        s.on_message(R"([{"cmd":"Connected"}])", out);
        expect(s.new_game_plus() == 0, "older seeds default off on reconnect");
    }
    ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
    s.book().slots[2] = {"other-seed", "Ratchet"};
    s.save_loaded({}, 2, out);
    s.on_message(R"([{"cmd":"RoomInfo","seed_name":"this-seed"},{"cmd":"Connected","slot_data":{"start_in_new_game_plus":1}}])", out);
    expect(s.foreign_save() && s.new_game_plus() == -1, "foreign saves never receive mode changes");
}

void test_npc_infobots() {
    std::vector<std::string> out;
    for (const json value : {json(true), json(1), json(false), json(0), json("true"), json(2), json(nullptr)}) {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        expect(s.npc_infobots() == -1, "mode unknown before connecting");
        s.on_open();
        s.on_message(json::array({{{"cmd", "Connected"}, {"slot_data", {{"npc_infobot_checks", value}}}}}).dump(), out);
        expect(s.npc_infobots() == -1, "mode withheld before save judgment");
        s.save_loaded({}, -1, out);
        const bool enabled = value == json(true) || value == json(1);
        expect(s.npc_infobots() == int(enabled), "only true or one enables NPC Infobots");
        s.on_close();
        expect(s.npc_infobots() == -1, "no mode applied while disconnected");
        s.on_open();
        s.on_message(R"([{"cmd":"Connected"}])", out);
        expect(s.npc_infobots() == 0, "older seeds default off on reconnect");
    }
    ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
    s.book().slots[2] = {"other-seed", "Ratchet"};
    s.save_loaded({}, 2, out);
    s.on_message(R"([{"cmd":"RoomInfo","seed_name":"this-seed"},{"cmd":"Connected","slot_data":{"npc_infobot_checks":1}}])", out);
    expect(s.foreign_save() && s.npc_infobots() == -1, "foreign saves never receive mode changes");
}

void test_items_menu() {
    std::vector<std::string> out;
    for (const json value : {json(true), json(1), json(false), json(0), json("true"), json(2), json(nullptr)}) {
        ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
        expect(s.shuffle_items() == -1, "mode unknown before connecting");
        s.on_open();
        s.on_message(json::array({{{"cmd", "Connected"}, {"slot_data", {{"shuffle_items", value}}}}}).dump(), out);
        expect(s.shuffle_items() == -1, "mode withheld before save judgment");
        s.save_loaded({}, -1, out);
        const bool enabled = value == json(true) || value == json(1);
        expect(s.shuffle_items() == int(enabled), "only true or one enables Items menu");
        s.on_close();
        expect(s.shuffle_items() == -1, "no mode applied while disconnected");
        s.on_open();
        s.on_message(R"([{"cmd":"Connected"}])", out);
        expect(s.shuffle_items() == 0, "older seeds default off on reconnect");
    }
    ap::Session s({AP_GAME, "Ratchet", "", "uuid"});
    s.book().slots[2] = {"other-seed", "Ratchet"};
    s.save_loaded({}, 2, out);
    s.on_message(R"([{"cmd":"RoomInfo","seed_name":"this-seed"},{"cmd":"Connected","slot_data":{"shuffle_items":1}}])", out);
    expect(s.foreign_save() && s.shuffle_items() == -1, "foreign saves never receive mode changes");
}

}  // namespace

// The Playthrough section of a spoiler log, and the page's store of it.
void test_playthrough() {
    const std::string spoiler =
        "Archipelago Version 0.6.7  -  Seed: 1\r\n\r\nLocations:\r\n\r\nVeldin: a: B\r\n\r\n"
        "Playthrough:\r\n\r\n0: {\r\n\r\n}\r\n1: {\r\n  Veldin: the way to Novalis: Novalis Coordinates (NPC)\r\n}\r\n"
        "2: {\r\n  Novalis: gold bolt 1 (Ratchet): Sword (Link)\r\n}\r\n\r\nPaths:\r\n\r\nVictory: x\r\n";
    const std::string section = ap::playthrough_section(spoiler);
    expect(section.rfind("0: {\n", 0) == 0, "the section starts at its first step");
    expect(section.find("  Veldin: the way to Novalis: Novalis Coordinates (NPC)\n") != std::string::npos,
           "a step's places are kept");
    expect(section.find("Paths") == std::string::npos && section.back() == '\n'
               && section.substr(section.size() - 3) == "\n}\n",
           "the section ends before the next heading");
    expect(section.find('\r') == std::string::npos, "line ends are plain");
    expect(ap::playthrough_section("Locations:\nA: B\n").empty(), "no section, nothing");
    expect(ap::playthrough_section(spoiler, 20).size() <= 20, "the section is cut to its room");

    const json found = json::parse(ap::playthrough_page("123", "C:/out/AP_123/AP_123_Spoiler.txt", "C:/out", &section));
    expect(found.at("version") == 1 && found.at("room") == "123" && found.at("text") == section,
           "the page's store holds the section");
    const json none = json::parse(ap::playthrough_page("123", "", "C:/out", nullptr));
    expect(none.at("text").is_null() && none.at("looked") == "C:/out" && none.at("file") == "",
           "no spoiler: where it was looked for");
}

int main() {
    int animation_item=-1;
    expect(ap_acquisition_kind(AP_BASE+AP_GOLD_BOLT_OFFSET,1,&animation_item)==AP_ACQUIRE_GOLD,
        "Gold Bolt rewards choose the Gold Bolt sequence");
    expect(ap_acquisition_kind(AP_BASE+ITEM_DEVASTATOR,1,&animation_item)==AP_ACQUIRE_WEAPON
        && animation_item==ITEM_DEVASTATOR,"weapon rewards choose their own purchase demo");
    expect(ap_acquisition_kind(AP_BASE+AP_PLANET_OFFSET+LEVEL_EUDORA,1,&animation_item)==AP_ACQUIRE_INFOBOT
        && animation_item==LEVEL_EUDORA,"coordinate rewards choose the destination's Infobot video");
    expect(ap_acquisition_kind(AP_BASE+ITEM_HELI_PACK,1,&animation_item)==AP_ACQUIRE_NONE
        && ap_acquisition_kind(AP_BASE+ITEM_DEVASTATOR,0,&animation_item)==AP_ACQUIRE_NONE,
        "gadgets without a demo and foreign-game rewards collect without a sequence");
    for (int i=0;i<SPECIAL_COUNT;++i) {
        const rando_reward special={REWARD_SPECIAL,(uint8_t)i};
        const auto id=ap_item_id(special);
        const auto round=ap_reward_of(id);
        expect(round.kind==REWARD_SPECIAL && round.value==i,"special item IDs round trip");
        expect(id>=AP_BASE+AP_SPECIAL_OFFSET && id<AP_BASE+AP_SPECIAL_OFFSET+SPECIAL_COUNT,"special IDs use their own range");
    }

    test_websocket();
    test_ping_leaves_receive();
    test_inflate();
    test_ids();
    test_session();
    test_playthrough();
    test_save();
    test_starting_planet();
    test_new_game_plus();
    test_panda();
    test_npc_infobots();
    test_items_menu();
    std::printf(g_failures == 0 ? "unit: ok\n" : "unit: %d failed\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
