// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The mod as the port loads it: the built library opened, given a host table and game memory of
// the test's own, and pointed at an Archipelago server the test runs on the loopback (plain ws://).
// It checks that an item the server sends is given, that a location had gives nothing and is sent
// to the server, that a gold bolt found is sent, and that Drek's ending is the goal.
//
//   archipelago_load_test <the built mod>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "ap_ids.h"
#include "menu_save_api.h"
#include "menu_items.h"
#include "ap_gold_weapons.h"
#include "ap_npc_infobots.h"
#include "ap_skills.h"
#include "discs.h"
#include "hooks.h"
#include "openrac/openrac_mod.h"
#include "panda_world.hpp"
#include "rando.h"
#include "websocket.hpp"

#include <nlohmann/json.hpp>

#ifdef _WIN32
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
using socket_t = SOCKET;

static void close_socket(socket_t s) {
    closesocket(s);
}

static void* open_library(const char* p) {
    return (void*)LoadLibraryA(p);
}

static void* symbol(void* lib, const char* n) {
    return (void*)GetProcAddress((HMODULE)lib, n);
}
#else
#include <dlfcn.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
using socket_t = int;

static void close_socket(socket_t s) {
    close(s);
}

static void* open_library(const char* p) {
    return dlopen(p, RTLD_NOW | RTLD_LOCAL);
}

static void* symbol(void* lib, const char* n) {
    return dlsym(lib, n);
}
#endif

using nlohmann::json;

namespace {

int g_failures = 0;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                               \
            ++g_failures;                                                                          \
        }                                                                                          \
    } while (0)

// ---- the game ----

constexpr std::size_t kMemory = 32u << 20;
std::vector<std::uint8_t> g_memory(kMemory);
const rando_disc* D = &k_rando_discs[0];
openrac_frame_fn g_frame;
void* g_frame_user;
int g_hooks;
std::vector<std::pair<std::string, void*>> g_replacements;
int g_level = LEVEL_NOVALIS;
int g_scene = -1;
int g_phase = OPENRAC_PLAY_PLAYING;
bool g_vendor_present;
int g_gives;
std::string g_notice;
int g_notice_clears;
std::string g_server;
bool g_new_game_plus;
bool g_items_mode;
uint32_t g_menu_data[4]; // magic, the checks, Raritanium, the bolt packs paid; then the room
openrac_frame_fn g_menu_restore;
int g_menu_source;
uint32_t special_base() { return std::strcmp(D->version,"pal")==0 ? 0x13D490u : 0x13D388u; }
// The mod's save record: the Items menu's three words, then the room the game belongs to.
std::string g_menu_room;
int menu_save_set(openrac_mod*,const void* bytes,uint32_t n) {
    CHECK(n>=sizeof g_menu_data); std::memcpy(g_menu_data,bytes,sizeof g_menu_data);
    g_menu_room.assign(static_cast<const char*>(bytes)+sizeof g_menu_data,n-sizeof g_menu_data);
    return OPENRAC_HOOK_OK;
}
uint32_t menu_save_get(openrac_mod*,void* bytes,uint32_t n) {
    const uint32_t total=uint32_t(sizeof g_menu_data+g_menu_room.size());
    if(bytes!=nullptr && n>=total) {
        std::memcpy(bytes,g_menu_data,sizeof g_menu_data);
        std::memcpy(static_cast<char*>(bytes)+sizeof g_menu_data,g_menu_room.data(),g_menu_room.size());
    }
    return total;
}
int menu_save_watch(openrac_mod*,openrac_frame_fn fn,void*) { g_menu_restore=fn; return OPENRAC_HOOK_OK; }

bool g_gold_mode;
bool g_npc_mode;
int g_npc_purchases;
uint8_t g_serialized_planets[LEVEL_COUNT];
uint32_t g_serialized_checks;
bool g_missing_gold_hook;
std::string g_data_dir;
int g_save_updates;
int g_bolts = 2000;
int32_t (*g_unspent)();

std::uint8_t* at(std::uint32_t a) {
    return g_memory.data() + a;
}

// The bolt count (gBolts), and collect_bolt: a 5-bolt bolt picked up.
std::uint32_t bolt_address() { return std::strcmp(D->version, "pal") == 0 ? 0x15EE98u : 0x15ED98u; }
int32_t bolts_now() { int32_t v; std::memcpy(&v, at(bolt_address()), 4); return v; }
void game_collect_bolt(uint32_t) { const int32_t v = bolts_now() + 5; std::memcpy(at(bolt_address()), &v, 4); }

void set_level(int level) {
    std::memcpy(at(D->level), &level, 4);
    g_level = level;
}

// The game's banner: what GiveItem and UnlockPlanet write in another level's text.
void game_banner() {
    std::memcpy(at(D->banner_text), "Paradox", 8);
    const int32_t ticks = 99;
    std::memcpy(at(D->banner_ticks), &ticks, 4);
}

void game_give(int32_t id, int32_t) {
    if (id == ITEM_DEVASTATOR) {
        const std::uint32_t gold = std::strcmp(D->version, "pal") == 0 ? 0x13E620 : 0x13E520;
        CHECK(*at(gold + id) == 1); // variant is set before initial ammo/model setup
    }
    *at(D->owned + id) = 1;
    *at(D->obtained + id) = 1;
    ++g_gives;
    game_banner();
}

void game_unlock(int32_t planet) {
    *at(D->planets + planet) = 1;
    game_banner();
}

int g_ship_saw = -1;
int g_class22_saw = -1;
int g_helps;

void game_ship(int32_t) {
    g_ship_saw = *at(D->owned + ITEM_O2_MASK);
}

void game_class22(openrac_gaddr) {
    g_class22_saw = *at(D->owned + ITEM_O2_MASK);
}

int32_t game_help(int32_t, int32_t) {
    ++g_helps;
    return 0;
}

// A selector spy: the hook must preserve arguments, output and pickup count while
// presenting only owned ammo weapons, including those absent from vendor stock.
std::vector<uint8_t> g_drop_stock;
openrac_gaddr g_drop_moby;
int32_t game_drop(openrac_gaddr moby, openrac_gaddr out_item) {
    g_drop_moby = moby;
    g_drop_stock.assign(at(D->vendor_stock), at(D->vendor_stock) + VENDOR_STOCK_SIZE);
    int32_t item;
    std::memcpy(&item, at(out_item), 4);
    if (item <= 0) {
        item = g_drop_stock[0] == 0xff ? ITEM_BOMB_GLOVE : g_drop_stock[0] & 0x3f;
        std::memcpy(at(out_item), &item, 4);
    }
    return 2;
}

void game_void() {}

void game_i32(int32_t) {}
void game_new_game_plus(int32_t) {
    const int zero = 0;
    std::memcpy(at(D->save_tag), &zero, 4);
}

int32_t game_count() {
    return 0;
}

void game_moby(openrac_gaddr) {}

void game_gold_case(openrac_gaddr moby) {
    std::uint32_t pvars;
    std::memcpy(&pvars, at(moby + MOBY_PVARS), 4);
    const int base = ITEM_BOMB_GLOVE;
    const std::uint32_t gold = std::strcmp(D->version, "pal") == 0 ? 0x13E620 : 0x13E520;
    int16_t cls;
    std::memcpy(&cls, at(moby + 0xA6), sizeof cls);
    if (cls >= 0x5B0 && cls < 0x5BA) {
        CHECK(*at(gold + base) == 1); // the checked slot, independent of its mesh class
        return;
    }
    if (*at(pvars + 4) == 2 && *at(D->owned + base) && !*at(gold + base) && g_unspent() >= 4 && g_bolts >= 1000) {
        g_bolts -= 1000;
        *at(gold + base) = 1;
        CHECK(g_unspent() == 36); // a purchase in flight spends currency immediately
    }
}

void game_save_update() {
    ++g_save_updates;
    const auto mc = std::strcmp(D->version, "pal") == 0 ? 0x13D390u : 0x13D290u;
    int state, sub, busy;
    std::memcpy(&state, at(mc + 0xDC), 4);
    std::memcpy(&sub, at(mc + 0xE0), 4);
    std::memcpy(&busy, at(mc + 0xD4), 4);
    if (state == 20 && sub == 3 && !busy) {
        state = 0;
        std::memcpy(at(mc + 0xDC), &state, 4);
    }
}
int32_t game_restore_data(uint32_t, int32_t, uint32_t) { return 1; }
const char* data_dir(openrac_mod*) { return g_data_dir.c_str(); }
std::string saved_book() {
    std::ifstream in(std::filesystem::path(g_data_dir) / "save-slots.tsv");
    return std::string(std::istreambuf_iterator<char>(in), {});
}

void* replacement(const char* name);
std::uint8_t g_saved_owned[RANDO_ITEM_COUNT];
int g_save_snapshots;
void game_serialize(uint32_t) {
    std::memcpy(g_saved_owned, at(D->owned), sizeof g_saved_owned);
    ++g_save_snapshots;
    std::memcpy(g_serialized_planets,at(D->planets),LEVEL_COUNT);
    std::memcpy(&g_serialized_checks,at(D->save_tag),4);
}
void game_save_prepare(int32_t buffer, int32_t slot) {
    CHECK(buffer == 0x1234 && slot == 7);
    std::memcpy(g_saved_owned, at(D->owned), sizeof g_saved_owned);
    ++g_save_snapshots;
    ((void(*)(uint32_t))replacement("rac1.save.serialize"))(0);
    CHECK(std::memcmp(g_saved_owned, at(D->owned), sizeof g_saved_owned) == 0);
}
int32_t game_request_autosave(int32_t slot, int32_t flags) {
    CHECK(slot == 7 && flags == -1);
    std::memcpy(g_saved_owned, at(D->owned), sizeof g_saved_owned);
    ++g_save_snapshots;
    auto prepare = (void(*)(int32_t,int32_t))replacement("rac1.save.prepare");
    if (prepare) prepare(0x1234,7); else game_save_prepare(0x1234,7);
    CHECK(std::memcmp(g_saved_owned, at(D->owned), sizeof g_saved_owned) == 0);
    return 99;
}
int g_vendor_opens;
void game_open_vendor(uint32_t) { ++g_vendor_opens; }
int g_hero_saw_heli;
void game_hero_update() {
    g_hero_saw_heli = *at(D->owned + ITEM_HELI_PACK);
    ((void (*)(int32_t, int32_t))replacement("rac1.save.prepare"))(0x1234, 7);
    CHECK(*at(D->owned + ITEM_HELI_PACK) == g_hero_saw_heli);
}
void game_helga(uint32_t) {
    CHECK(*at(D->owned + ITEM_SWINGSHOT) == 1); // location checked, not item owned
    auto save = (int32_t(*)(int32_t,int32_t))replacement("rac1.save.request_autosave");
    CHECK((save ? save(7,-1) : game_request_autosave(7,-1)) == 99);
    CHECK(*at(D->owned + ITEM_SWINGSHOT) == 1); // NPC's view resumes afterward
}
void game_npc(uint32_t moby) {
    int16_t cls; std::memcpy(&cls,at(moby+0xA6),2);
    for (const auto& npc : k_ap_npcs) {
        if (npc.oclass==cls && npc.level==g_level && !*at(D->planets+npc.planet)) {
            ++g_npc_purchases;
            ((void(*)(int))replacement(OPENRAC_RAC1_HOOK_Planet_Unlock))(npc.planet);
            ((void(*)(uint32_t))replacement("rac1.save.serialize"))(0);
            break;
        }
    }
}

void menu_source_native(uint32_t) {
    if(g_menu_source==3) {
        const int index=*at(special_base()+4) ? 5 : 4;
        *at(special_base()+index)=1;
        const int max=index==4 ? 5 : 8;
        std::memcpy(at(D->level+0x1C),&max,4);
    } else if(g_menu_source==4) {
        *at(special_base()+1)=0; *at(D->owned+ITEM_PERSUADER)=1;
    } else *at(special_base()+menu_native_index(g_menu_source))=1;
    ((int32_t(*)(int32_t,int32_t))replacement("rac1.save.request_autosave"))(7,-1);
}

void* original_for(const std::string& name) {
    if(name=="rac1.moby.hoverboard_girl.update" || name=="rac1.moby.miner.update"
        || name=="rac1.moby.moby1428.update" || name=="rac1.moby.nanotech_vendor.update"
        || name=="rac1.moby.pokitaru_vendor.update") return (void*)menu_source_native;
    if (name == OPENRAC_RAC1_HOOK_Vendor_OpenMenu) return (void*)game_open_vendor;
    if (name == "rac1.player.update") return (void*)game_hero_update;
    if (name == "rac1.save.prepare") return (void*)game_save_prepare;
    if (name == "rac1.save.request_autosave") return (void*)game_request_autosave;
    if (name == OPENRAC_RAC1_HOOK_Moby_Helga_Update) return (void*)game_helga;
    if (name == "rac1.save.serialize") return (void*)game_serialize;
    for (const auto& npc : k_ap_npcs) if (name == npc.hook) return (void*)game_npc;
    if (name == ITEM_RANDOMIZER_HOOK_Save_NewGame) return (void*)game_void;
    if (name == "rac1.save.update_state") return (void*)game_save_update;
    if (name == "rac1.save.restore_data") return (void*)game_restore_data;
    if (name == ITEM_RANDOMIZER_HOOK_Save_NewGamePlus) return (void*)game_new_game_plus;
    if (name == OPENRAC_RAC1_HOOK_GoldBolts_CountUnspent) return (void*)game_count;
    if (name == OPENRAC_RAC1_HOOK_Moby_GoldWeaponCase_Update) return (void*)game_gold_case;

    if (name == OPENRAC_RAC1_HOOK_Moby_CollectBolt) return (void*)game_collect_bolt;
    if (name == OPENRAC_RAC1_HOOK_Item_Give) {
        return (void*)game_give;
    }
    if (name == OPENRAC_RAC1_HOOK_Planet_Unlock) {
        return (void*)game_unlock;
    }
    if (name == OPENRAC_RAC1_HOOK_Vendor_InitLevelStock) {
        return (void*)game_void;
    }
    if (name == OPENRAC_RAC1_HOOK_Ammo_ChooseDrop) return (void*)game_drop;
    if (name == OPENRAC_RAC1_HOOK_Vendor_BuildItemList) {
        return (void*)game_i32;
    }
    if (name == OPENRAC_RAC1_HOOK_GoldBolts_CountCollected) {
        return (void*)game_count;
    }
    if (name == OPENRAC_RAC1_HOOK_Ship_InitTransition) {
        return (void*)game_ship;
    }
    if (name == OPENRAC_RAC1_HOOK_Moby_Class22_Update) {
        return (void*)game_class22;
    }
    if (name == OPENRAC_RAC1_HOOK_Help_Request) {
        return (void*)game_help;
    }
    return (void*)game_moby;
}

void* replacement(const char* name) {
    for (const auto& [n, fn] : g_replacements) {
        if (n == name) {
            return fn;
        }
    }
    return nullptr;
}

// ---- the host ----

void host_log(openrac_mod*, int, const char* text) {
    std::printf("  mod: %s\n", text);
}

void host_fail(openrac_mod*, const char* reason) {
    std::printf("  mod failed: %s\n", reason);
}

int setting_bool(openrac_mod*, const char*) {
    return 0;
}

int64_t setting_int(openrac_mod*, const char*) {
    return 0;
}

double setting_float(openrac_mod*, const char*) {
    return 0;
}

const char* setting_string(openrac_mod*, const char* key) {
    if (std::strcmp(key, "server") == 0) {
        return g_server.c_str();
    }
    if (std::strcmp(key, "slot") == 0) {
        return "Ratchet";
    }
    return "";
}

int host_hook(openrac_mod*, const char* name, const char*, void* fn, void** original) {
    ++g_hooks;
    if (g_missing_gold_hook && std::strcmp(name, OPENRAC_RAC1_HOOK_GoldBolts_CountUnspent) == 0) return OPENRAC_HOOK_UNKNOWN;
    g_replacements.emplace_back(name, fn);
    *original = original_for(name);
    return OPENRAC_HOOK_OK;
}

int host_on_frame(openrac_mod*, openrac_frame_fn fn, void* user) {
    g_frame = fn;
    g_frame_user = user;
    return OPENRAC_HOOK_OK;
}

void* host_function(const char*) {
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

int play_status(openrac_play_status* s) {
    s->phase = g_phase;
    s->level = g_level;
    s->loads = 1;
    return OPENRAC_HOOK_OK;
}

int scene_playing(int*) {
    return g_scene;
}

int moby_list(openrac_moby* out, int max) {
    if (g_vendor_present && max > 0) {
        std::memset(out, 0, sizeof *out);
        out->oclass = 0xB;
        out->slot = 0;
        return 1;
    }
    return 0;
}

int moby_deletion(int, openrac_moby_deletion*) {
    return OPENRAC_HOOK_UNKNOWN;
}

int play_notice(openrac_mod*, const char* text) {
    g_notice = text != nullptr ? text : "";
    if (g_notice.empty()) ++g_notice_clears;
    return OPENRAC_HOOK_OK;
}

openrac_api make_api() {
    openrac_api api;
    std::memset(&api, 0, sizeof api);
    api.size = sizeof api;
    api.api_major = OPENRAC_MOD_API_MAJOR;
    api.api_minor = OPENRAC_MOD_API_MINOR;
    api.game = "rac1";
    api.version = D->version;
    api.memory = g_memory.data();
    api.log = host_log;
    api.fail = host_fail;
    api.setting_bool = setting_bool;
    api.setting_int = setting_int;
    api.setting_float = setting_float;
    api.setting_string = setting_string;
    api.hook = host_hook;
    api.data_dir = data_dir;
    api.on_frame = host_on_frame;
    api.function = host_function;
    api.relocate_data = identity;
    api.relocate_level_data = identity_level;
    api.loaded_level = loaded_level;
    api.play_status = play_status;
    api.scene_playing = scene_playing;
    api.moby_list = moby_list;
    api.moby_deletion = moby_deletion;
    api.play_notice = play_notice;
    return api;
}

// ---- the server ----

std::mutex g_mutex;
std::set<std::int64_t> g_checked;
bool g_goal = false;
bool g_connected = false;
std::atomic<bool> g_stop{false};

// Frames to the client: a server's are not masked.
std::string server_frame(const std::string& text) {
    std::string f;
    f += char(0x81);
    if (text.size() < 126) {
        f += char(text.size());
    } else {
        f += char(126);
        f += char((text.size() >> 8) & 0xFF);
        f += char(text.size() & 0xFF);
    }
    return f + text;
}

bool send_all(socket_t s, const std::string& data) {
    return ::send(s, data.data(), int(data.size()), 0) == int(data.size());
}

void serve(socket_t listener) {
    socket_t c = accept(listener, nullptr, nullptr);
    std::string buffer;
    char chunk[4096];

    // The handshake.
    while (buffer.find("\r\n\r\n") == std::string::npos) {
        const long n = recv(c, chunk, sizeof chunk, 0);
        if (n <= 0) {
            return;
        }
        buffer.append(chunk, std::size_t(n));
    }

    const std::size_t k = buffer.find("Sec-WebSocket-Key: ") + 19;
    const std::string key = buffer.substr(k, buffer.find("\r\n", k) - k);
    buffer.erase(0, buffer.find("\r\n\r\n") + 4);
    send_all(
        c,
        "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
        "Sec-WebSocket-Accept: "
            + ap::ws::accept_for(key) + "\r\n\r\n"
    );
    send_all(c, server_frame(R"([{"cmd":"RoomInfo","seed_name":"test-seed","games":["Ratchet & Clank"]}])"));

    while (!g_stop) {
        ap::ws::Opcode op;
        bool fin = false, bad = false;
        std::string payload;

        while (ap::ws::decode(buffer, op, fin, payload, bad)) {
            for (const json& p : json::parse(payload)) {
                const std::string cmd = p.at("cmd");
                std::lock_guard<std::mutex> lock(g_mutex);

                if (cmd == "Connect") {
                    CHECK(p.at("name") == "Ratchet" && p.at("game") == AP_GAME);
                    CHECK(p.at("slot_data") == true);
                    json connected = json::array({
                        {{"cmd", "Connected"},
                         {"team", 0},
                         {"slot", 1},
                         {"slot_data", {{"start_in_new_game_plus", int(g_new_game_plus)}, {"shuffle_gold_weapons", int(g_gold_mode)}, {"npc_infobot_checks", int(g_npc_mode)}, {"shuffle_items", int(g_items_mode)}}},
                         {"players", json::array()},
                         {"missing_locations", json::array()},
                         {"checked_locations", json::array()},
                         {"slot_info", json::object()}},
                        {{"cmd", "ReceivedItems"},
                         {"index", 0},
                         {"items",
                          json::array(
                              {{{"item", AP_BASE + ITEM_HELI_PACK},
                                {"location", 1},
                                {"player", 2},
                                {"flags", 1}}}
                          )}},
                    });
                    connected[1]["items"].push_back({{"item", AP_BASE + AP_GOLD_WEAPON_OFFSET + ITEM_DEVASTATOR},
                                                     {"location", 2}, {"player", 2}, {"flags", 1}});
                    for (int i = 0; i < (g_gold_mode ? 48 : 8); ++i) connected[1]["items"].push_back(
                        {{"item", AP_BASE + AP_GOLD_BOLT_OFFSET}, {"location", 3 + i}, {"player", 2}, {"flags", 0}});
                    if(g_items_mode) for(int special : {SPECIAL_ZOOMERATOR,SPECIAL_ULTRA_NANOTECH})
                        connected[1]["items"].push_back({{"item",AP_BASE+AP_SPECIAL_OFFSET+special},
                            {"location",100+special},{"player",2},{"flags",1}});
                    if (g_npc_mode) for (int i = 0; i < AP_NPC_COUNT; ++i)
                        connected[0]["missing_locations"].push_back(ap_npc_id(i));
                    // The bolt options (with save data, which keeps the packs paid).
                    if (g_items_mode) {
                        connected[0]["slot_data"]["pack_size_bolts"] = 1000;
                        connected[0]["slot_data"]["enable_bolt_multiplier"] = 3;
                        connected[0]["slot_data"]["metal_bolt_multiplier"] = 10;
                        for (int i = 0; i < 2; ++i) connected[1]["items"].push_back(
                            {{"item", AP_BOLT_PACK}, {"location", 200 + i}, {"player", 2}, {"flags", 0}});
                    }
                    send_all(c, server_frame(connected.dump()));
                    g_connected = true;
                } else if (cmd == "LocationChecks") {
                    for (const json& id : p.at("locations")) {
                        g_checked.insert(id.get<std::int64_t>());
                    }
                } else if (cmd == "StatusUpdate") {
                    g_goal = p.at("status") == 30;
                }
            }
        }

        timeval tv{0, 20000};
        fd_set set;
        FD_ZERO(&set);
        FD_SET(c, &set);

        if (select(int(c) + 1, &set, nullptr, nullptr, &tv) > 0) {
            const long n = recv(c, chunk, sizeof chunk, 0);
            if (n <= 0) {
                break;
            }
            buffer.append(chunk, std::size_t(n));
        }
    }

    close_socket(c);
}

// Runs the mod's frames until cond holds (or a few seconds pass).
template <class F>
bool frames_until(F cond) {
    for (int i = 0; i < 400; ++i) {
        g_frame(g_frame_user);
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            if (cond()) {
                return true;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

std::int64_t location_id(int kind, int level, int key) {
    for (std::size_t i = 0; i < AP_ROW_COUNT; ++i) {
        const rando_location& l = rando_locations[i];
        if (l.kind == kind && l.level == level && l.key == key) {
            return ap_location_id(&l);
        }
    }
    return -1;
}

// Panda291's world's locations are the mod's checks, every one but the starting Bomb Glove: the
// table's rows, the NPCs', the gold weapons' and the skill points'.
void check_panda_locations() {
    std::set<std::int64_t> checks;
    for (std::size_t i = 0; i < AP_ROW_COUNT; ++i) {
        const rando_location& l = rando_locations[i];
        const std::int64_t id = ap_location_id(&l);
        if (ap_is_location(&l) || ap_id_is_npc(id)) checks.insert(id);
    }
    for (int base : k_ap_gold_bases) checks.insert(ap_gold_case_id(base));
    for (const ap_skill_point& s : k_ap_skill_points) checks.insert(ap_skill_id(&s));
    int mapped = 0;
    for (const std::int64_t id : checks) {
        const std::int64_t theirs = ap::panda::location_out(id);
        if (theirs < 0) {
            CHECK(id == location_id(LOC_START, LEVEL_VELDIN, ITEM_BOMB_GLOVE));
            continue;
        }
        CHECK(ap::panda::location_in(theirs) == id);
        ++mapped;
    }
    CHECK(mapped == 134);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: archipelago_load_test <mod>\n");
        return 2;
    }

    if (argc > 2 && std::strcmp(argv[2], "ntsc") == 0) {
        D = &k_rando_discs[1];
    }
    g_new_game_plus = argc > 3 && std::strcmp(argv[3], "ngplus") == 0;
    for (int i = 2; i < argc; ++i) if (std::strcmp(argv[i], "npc") == 0) g_npc_mode = true;
    for(int i=2;i<argc;++i) if(std::strcmp(argv[i],"items")==0) g_items_mode=true;
    g_gold_mode = argc > 4 && std::strcmp(argv[4], "gold") == 0;
    g_missing_gold_hook = argc > 5;
    check_panda_locations();

#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif

    // The server on a free port of the loopback.
    socket_t listener = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof addr);
    listen(listener, 1);
    socklen_t len = sizeof addr;
    getsockname(listener, reinterpret_cast<sockaddr*>(&addr), &len);
    g_server = "ws://127.0.0.1:" + std::to_string(ntohs(addr.sin_port));
    std::thread server(serve, listener);

    void* lib = open_library(argv[1]);
    CHECK(lib != nullptr);
    if (lib == nullptr) {
        return 1;
    }
    auto query = (openrac_mod_query_fn)symbol(lib, OPENRAC_MOD_QUERY);
    auto load = (openrac_mod_load_fn)symbol(lib, OPENRAC_MOD_LOAD);
    auto unload = (openrac_mod_unload_fn)symbol(lib, OPENRAC_MOD_UNLOAD);
    openrac_mod_info info{};
    query(&info);
    CHECK(std::strcmp(info.id, "archipelago") == 0);

    if (argc > 2 && std::strcmp(argv[2], "ntsc") == 0) {
        D = &k_rando_discs[1];
    }
    set_level(LEVEL_NOVALIS);
    *at(D->planets + LEVEL_NOVALIS) = 1;
    const auto dir = std::filesystem::current_path() / ("ap-save-test-" + std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(dir);
    g_data_dir = dir.string();
    { std::ofstream book(dir / "save-slots.tsv"); book << "4\told-seed\tRatchet\n"; }
    menu_save_api ext{};
#if OPENRAC_MOD_API_MINOR < 16
    openrac_api* base=&ext.base;
#else
    openrac_api* base=&ext;
#endif
    *base=make_api();
    if(g_items_mode) {
        base->size=sizeof ext; base->api_minor=16;
        ext.save_data_set=menu_save_set; ext.save_data_get=menu_save_get; ext.on_save_data=menu_save_watch;
    }
    const openrac_api& api=*base;
    CHECK(load(&api, reinterpret_cast<openrac_mod*>(1)) == 0);
    CHECK(g_hooks == (g_items_mode ? 52 : 47) && g_frame != nullptr);
    CHECK(replacement("rac1.moby.moby743.update") != nullptr);
    CHECK(replacement("rac1.moby.moby744.update") != nullptr);
    const std::uint32_t challenge = std::strcmp(D->version, "pal") == 0 ? 0x15EFA0 : 0x15EEA0;
    CHECK(*at(challenge) == 0);

    // A new save can remember an unowned Bomb Glove in both equip shortcuts. Stock cleanup
    // must not be required: this reproduces the start with no newly inserted ammunition row.
    const std::uint32_t hero = std::strcmp(D->version, "pal") == 0 ? 0x13F450 : 0x13F350;
    const auto put = [](std::uint32_t address, int value) { std::memcpy(at(address), &value, 4); };
    const auto get = [](std::uint32_t address) {
        int value;
        std::memcpy(&value, at(address), 4);
        return value;
    };
    // Run on both discs: an out-of-order starting weapon must reach the selector.
    auto drop = (openrac_rac1_Ammo_ChooseDrop)replacement(OPENRAC_RAC1_HOOK_Ammo_ChooseDrop);
    constexpr uint32_t output = 0x120000, dropper = 0x121000;
    std::vector<uint8_t> saved_owned(at(D->owned), at(D->owned) + RANDO_ITEM_COUNT);
    std::vector<uint8_t> saved_prices(at(D->item_price_table), at(D->item_price_table) + VENDOR_ITEM_COUNT * 0x18);
    std::vector<uint8_t> saved_stock(at(D->vendor_stock), at(D->vendor_stock) + VENDOR_STOCK_SIZE);
    std::memset(at(D->owned), 0, RANDO_ITEM_COUNT);
    std::memset(at(D->item_price_table), 0, VENDOR_ITEM_COUNT * 0x18);
    std::memset(at(D->vendor_stock), 0xff, VENDOR_STOCK_SIZE);
    *at(D->vendor_stock) = ITEM_BOMB_GLOVE | 0x40;
    std::vector<uint8_t> real_stock(at(D->vendor_stock), at(D->vendor_stock) + VENDOR_STOCK_SIZE);
    *at(D->owned + ITEM_DEVASTATOR) = 1;
    *at(D->owned + ITEM_HELI_PACK) = 1; // owned non-ammo gadget must be excluded
    *at(D->item_price_table + ITEM_DEVASTATOR * 0x18 + 8) = 1;
    *at(D->item_price_table + ITEM_BOMB_GLOVE * 0x18 + 8) = 1; // unowned must be excluded
    put(output, -1);
    CHECK(drop(dropper, output) == 2);
    CHECK(g_drop_moby == dropper && get(output) == ITEM_DEVASTATOR);
    CHECK(g_drop_stock[0] == (ITEM_DEVASTATOR | 0x40));
    for (int i = 1; i < VENDOR_STOCK_SIZE; ++i) CHECK(g_drop_stock[i] == 0xff);
    CHECK(std::memcmp(at(D->vendor_stock), real_stock.data(), VENDOR_STOCK_SIZE) == 0);
    // Assigned first-break ammo must pass through, even if that weapon is unowned.
    put(output, ITEM_BOMB_GLOVE);
    CHECK(drop(dropper, output) == 2 && get(output) == ITEM_BOMB_GLOVE);
    // No candidates: delegate the retail fallback with an empty, terminated list.
    *at(D->owned + ITEM_DEVASTATOR) = 0;
    put(output, -1);
    CHECK(drop(0, output) == 2 && get(output) == ITEM_BOMB_GLOVE);
    CHECK(g_drop_stock[0] == 0xff && g_drop_moby == 0);
    CHECK(std::memcmp(at(D->vendor_stock), real_stock.data(), VENDOR_STOCK_SIZE) == 0);
    std::memcpy(at(D->owned), saved_owned.data(), saved_owned.size());
    std::memcpy(at(D->item_price_table), saved_prices.data(), saved_prices.size());
    std::memcpy(at(D->vendor_stock), saved_stock.data(), saved_stock.size());

    auto init_stock = (openrac_rac1_Vendor_InitLevelStock)replacement(OPENRAC_RAC1_HOOK_Vendor_InitLevelStock);
    set_level(LEVEL_VELDIN);
    put(D->last_weapon, ITEM_BOMB_GLOVE);
    put(D->level + 8, ITEM_BOMB_GLOVE);
    put(hero + 0x10B8, ITEM_WRENCH);
    put(hero + 0x20B8, ITEM_BOMB_GLOVE);
    put(hero + 0x20F0, ITEM_BOMB_GLOVE);
    init_stock();
    CHECK(get(D->last_weapon) == ITEM_WRENCH);
    CHECK(get(D->level + 8) == ITEM_WRENCH);
    CHECK(get(hero + 0x20B8) == ITEM_WRENCH);
    CHECK(get(hero + 0x20F0) == ITEM_WRENCH);
    CHECK(*at(D->owned + ITEM_BOMB_GLOVE) == 0);

    // A late initialization, death or loaded save can restore those words. The frame guard
    // queues the normal wrench switch for a live Bomb Glove, without rewriting the live slot.
    put(D->last_weapon, ITEM_BOMB_GLOVE);
    put(D->level + 8, ITEM_BOMB_GLOVE);
    put(hero + 0x10B8, ITEM_BOMB_GLOVE);
    put(hero + 0x20D4, ITEM_BOMB_GLOVE);
    put(hero + 0x20B8, 0);
    g_frame(g_frame_user);
    CHECK(get(D->last_weapon) == ITEM_WRENCH && get(D->level + 8) == ITEM_WRENCH);
    CHECK(get(hero + 0x20B8) == ITEM_WRENCH);
    CHECK(get(hero + 0x10B8) == ITEM_BOMB_GLOVE); // game owns the moby switch

    // A valid weapon selection is preserved, and an owned Bomb Glove remains usable.
    *at(D->owned + ITEM_TESLA_CLAW) = 1;
    put(D->last_weapon, ITEM_TESLA_CLAW);
    put(D->level + 8, ITEM_TESLA_CLAW);
    put(hero + 0x20B8, ITEM_TESLA_CLAW);
    g_frame(g_frame_user);
    CHECK(get(D->last_weapon) == ITEM_TESLA_CLAW && get(D->level + 8) == ITEM_TESLA_CLAW);
    CHECK(get(hero + 0x20B8) == ITEM_TESLA_CLAW);
    *at(D->owned + ITEM_BOMB_GLOVE) = 1;
    put(D->last_weapon, ITEM_BOMB_GLOVE);
    put(D->level + 8, ITEM_BOMB_GLOVE);
    put(hero + 0x20B8, ITEM_BOMB_GLOVE);
    g_frame(g_frame_user);
    CHECK(get(D->last_weapon) == ITEM_BOMB_GLOVE && get(D->level + 8) == ITEM_BOMB_GLOVE);
    CHECK(get(hero + 0x20B8) == ITEM_BOMB_GLOVE);
    *at(D->owned + ITEM_BOMB_GLOVE) = 0;
    set_level(LEVEL_NOVALIS);

    // The server's Heli-Pack is given, its obtained byte left to its own location.
    CHECK(frames_until([] { return g_connected; }));
    CHECK(frames_until([] { return *at(D->owned + ITEM_HELI_PACK) != 0; }));
    CHECK(*at(D->obtained + ITEM_HELI_PACK) == 0);
    CHECK(frames_until([challenge] { return *at(challenge) == int(g_new_game_plus); }));
    CHECK(*at(D->level + 0x9Cu) == int(g_gold_mode));
    if (g_new_game_plus) {
        // NG+ confirmation must expire even outside a playable level.
        const int clears_before = g_notice_clears;
        set_level(-1);
        for (int tick = 0; tick < 180; ++tick) g_frame(g_frame_user);
        CHECK(g_notice_clears > clears_before);
        set_level(-1);
        *at(challenge) = 0;
        g_frame(g_frame_user);
        CHECK(*at(challenge) == 0);
        set_level(LEVEL_NOVALIS);
        g_frame(g_frame_user);
        CHECK(*at(challenge) == 1);
        CHECK(*at(D->owned + ITEM_RYNO) == 0); // no completed-save inventory imported
    } else {
        *at(challenge) = 1;
        g_frame(g_frame_user);
        CHECK(*at(challenge) == 1); // false does not downgrade an earned NG+ save
        *at(challenge) = 0;
    }

    // Gold items grant their base weapon and the real retail upgrade without buying a case.
    const std::uint32_t gold = std::strcmp(D->version, "pal") == 0 ? 0x13E620 : 0x13E520;
    CHECK(frames_until([gold] { return *at(gold + ITEM_DEVASTATOR) != 0; }));
    CHECK(*at(D->owned + ITEM_DEVASTATOR) == 1);
    CHECK(*at(D->obtained + ITEM_DEVASTATOR) == 0);
    if (g_gold_mode && !g_missing_gold_hook) {
        g_unspent = (int32_t (*)())replacement(OPENRAC_RAC1_HOOK_GoldBolts_CountUnspent);
        CHECK(g_unspent() == 40); // gold drops cap at 40; the received upgrade spends nothing
        auto update_case = (openrac_rac1_Moby_GoldWeaponCase_Update)replacement(OPENRAC_RAC1_HOOK_Moby_GoldWeaponCase_Update);
        const std::uint32_t moby = 0x100000, vars = 0x110000;
        put(moby + MOBY_PVARS, vars);
        const int16_t cls = 304;
        std::memcpy(at(moby + 0xA6), &cls, 2);
        put(vars + 0x40, 0);
        put(std::strcmp(D->version, "pal") == 0 ? 0x1DEDE0 : 0x1DEB10, ITEM_BOMB_GLOVE);
        *at(vars + 4) = 2;
        const int before = g_bolts;
        g_bolts = 999;
        update_case(moby);
        CHECK(g_bolts == 999 && g_unspent() == 40); // unaffordable cases do not check or charge
        g_bolts = before;
        *at(D->owned + ITEM_BOMB_GLOVE) = 0;
        update_case(moby);
        CHECK(*at(D->owned + ITEM_BOMB_GLOVE) == 0);
        CHECK(g_bolts == before - 1000 && g_unspent() == 36);
        CHECK(*at(gold + ITEM_BOMB_GLOVE) == 0); // the original case did not grant its gold weapon
        const std::int64_t check = ap_gold_case_id(ITEM_BOMB_GLOVE);
        CHECK(frames_until([check] { return g_checked.count(check) != 0; }));
        const int after = g_bolts;
        update_case(moby);
        CHECK(g_bolts == after && g_unspent() == 36); // duplicate case, across either shop, costs nothing
        const int16_t display_cls = 0x5B7;
        std::memcpy(at(moby + 0xA6), &display_cls, sizeof display_cls);
        update_case(moby);
        CHECK(*at(gold + ITEM_BOMB_GLOVE) == 0); // real upgrade restored after display update
        std::memcpy(at(moby + 0xA6), &cls, sizeof cls);
        auto restart = (item_randomizer_Save_NewGamePlus)replacement(ITEM_RANDOMIZER_HOOK_Save_NewGamePlus);
        restart(0);
        CHECK(g_unspent() == 36); // completed-save restart keeps purchased checks/currency
        update_case(moby);
        CHECK(g_bolts == after);
    }

    // The physical vendor must include automatically generated ammo when its
    // last shuffled reward is gone, and recover if previously guarded empty.
    {
        uint8_t saved_owned[RANDO_ITEM_COUNT], saved_stock[VENDOR_STOCK_SIZE];
        std::memcpy(saved_owned, at(D->owned), sizeof saved_owned);
        std::memcpy(saved_stock, at(D->vendor_stock), sizeof saved_stock);
        uint8_t saved_planets[RANDO_PLANET_COUNT];
        std::memcpy(saved_planets, at(D->planets), sizeof saved_planets);
        std::memset(at(D->planets), 0, sizeof saved_planets); // no planet's weapon joins the stock
        std::memset(at(D->owned), 0, sizeof saved_owned);
        std::memset(at(D->vendor_stock), 0xFF, sizeof saved_stock);
        const uint32_t pool = std::strcmp(D->version, "pal") == 0 ? 0x160098 : 0x15FFD8;
        const uint32_t moby = 0x1800000;
        std::memcpy(at(pool), &moby, sizeof moby);
        const int16_t cls = 0xB;
        std::memcpy(at(moby + 0xA6), &cls, sizeof cls);
        *at(moby + 0x52) = 7;
        const uint16_t price = 1;
        std::memcpy(at(D->item_price_table + ITEM_GLOVE_OF_DOOM * 0x18 + 8), &price, 2);
        g_phase = OPENRAC_PLAY_MENU; // leave fixture inventory unchanged by gifts
        g_vendor_present = true;
        *at(D->owned + ITEM_GLOVE_OF_DOOM) = 1;
        g_frame(g_frame_user);
        CHECK(*at(moby + 0x52) == 7);
        *at(D->owned + ITEM_GLOVE_OF_DOOM) = 0;
        *at(D->owned + ITEM_WALLOPER) = 1; // owns a weapon, but no ammo to sell
        g_frame(g_frame_user);
        CHECK(*at(moby + 0x52) == 0);
        *at(D->owned + ITEM_GLOVE_OF_DOOM) = 1;
        g_frame(g_frame_user);
        CHECK(*at(moby + 0x52) == 7);
        g_frame(g_frame_user);
        CHECK(*at(moby + 0x52) == 7);
        g_vendor_present = false;
        std::memset(at(pool), 0, 4);
        std::memcpy(at(D->owned), saved_owned, sizeof saved_owned);
        std::memcpy(at(D->vendor_stock), saved_stock, sizeof saved_stock);
        std::memcpy(at(D->planets), saved_planets, sizeof saved_planets);
        g_phase = OPENRAC_PLAY_PLAYING;
    }

    // Reopening after the final reward is bought must be blocked without waiting a frame.
    {
        uint8_t saved_owned[RANDO_ITEM_COUNT], saved_stock[VENDOR_STOCK_SIZE];
        std::memcpy(saved_owned, at(D->owned), sizeof saved_owned);
        std::memcpy(saved_stock, at(D->vendor_stock), sizeof saved_stock);
        const uint8_t saved_check = *at(D->obtained + ITEM_GLOVE_OF_DOOM);
        std::memset(at(D->owned), 0, RANDO_ITEM_COUNT);
        std::memset(at(D->vendor_stock), 0xFF, VENDOR_STOCK_SIZE);
        *at(D->vendor_stock) = ITEM_GLOVE_OF_DOOM;
        *at(D->obtained + ITEM_GLOVE_OF_DOOM) = 0;
        auto open = (void (*)(uint32_t))replacement(OPENRAC_RAC1_HOOK_Vendor_OpenMenu);
        const int before = g_vendor_opens;
        open(0x180000);
        CHECK(g_vendor_opens == before + 1);
        *at(D->obtained + ITEM_GLOVE_OF_DOOM) = 1;
        open(0x180000);
        open(0);
        CHECK(g_vendor_opens == before + 1);
        *at(D->owned + ITEM_GLOVE_OF_DOOM) = 1;
        open(0x180000);
        CHECK(g_vendor_opens == before + 2); // ammo-only physical vendor is still usable
        std::memcpy(at(D->owned), saved_owned, sizeof saved_owned);
        std::memcpy(at(D->vendor_stock), saved_stock, sizeof saved_stock);
        *at(D->obtained + ITEM_GLOVE_OF_DOOM) = saved_check;
    }

    // Its banner, in another level's text, is not left on screen.
    CHECK(g_gives > 0 && std::strcmp(reinterpret_cast<char*>(at(D->banner_text)), "Paradox") != 0);

    // A tutorial whose place is not known yet stays the game's.
    auto help = (openrac_rac1_Help_Request)replacement(OPENRAC_RAC1_HOOK_Help_Request);
    CHECK(help(rando_item_helps[0].message, 0) == 0 && g_helps == 1);

    // Orxon: no O2 Mask shown until Clank's part is done; the real byte back; then as it is.
    auto ship = (openrac_rac1_Ship_InitTransition)replacement(OPENRAC_RAC1_HOOK_Ship_InitTransition);
    auto class22 =
        (openrac_rac1_Moby_Class22_Update)replacement(OPENRAC_RAC1_HOOK_Moby_Class22_Update);
    set_level(LEVEL_ORXON);
    *at(D->owned + ITEM_O2_MASK) = 1;
    ship(0);
    class22(0x00100000u);
    CHECK(g_ship_saw == 0 && g_class22_saw == 0 && *at(D->owned + ITEM_O2_MASK) == 1);
    *at(D->triggers + LEVEL_ORXON * 16 + ORXON_CLANK_MISSION) = 0xFF;
    ship(0);
    class22(0x00100000u);
    CHECK(g_ship_saw == 1 && g_class22_saw == 1);
    *at(D->triggers + LEVEL_ORXON * 16 + ORXON_CLANK_MISSION) = 0;
    *at(D->owned + ITEM_O2_MASK) = 0;
    set_level(LEVEL_NOVALIS);

    uint8_t pack_inventory[2] = {*at(D->owned + ITEM_HELI_PACK), *at(D->owned + ITEM_THRUSTER_PACK)};
    for (int heli = 0; heli <= 1; ++heli) {
        for (int thrust = 0; thrust <= 1; ++thrust) {
            *at(D->owned + ITEM_HELI_PACK) = (uint8_t)heli;
            *at(D->owned + ITEM_THRUSTER_PACK) = (uint8_t)thrust;
            ((void (*)())replacement("rac1.player.update"))();
            CHECK(g_hero_saw_heli == (heli || thrust));
            CHECK(g_saved_owned[ITEM_HELI_PACK] == heli);
            CHECK(g_saved_owned[ITEM_THRUSTER_PACK] == thrust);
            CHECK(*at(D->owned + ITEM_HELI_PACK) == heli);
        }
    }
    *at(D->owned + ITEM_HELI_PACK) = pack_inventory[0];
    *at(D->owned + ITEM_THRUSTER_PACK) = pack_inventory[1];

    // Helga's Swingshot: nothing given, the location had and sent.
    const int gives = g_gives;
    auto give = (openrac_rac1_Item_Give)replacement(OPENRAC_RAC1_HOOK_Item_Give);
    give(ITEM_SWINGSHOT, 1);
    CHECK(
        g_gives == gives && *at(D->owned + ITEM_SWINGSHOT) == 0
        && *at(D->obtained + ITEM_SWINGSHOT) == 1
    );
    // The checked location must not turn into an owned Swingshot in an NPC autosave.
    g_save_snapshots = 0;
    ((void(*)(uint32_t))replacement(OPENRAC_RAC1_HOOK_Moby_Helga_Update))(0);
    CHECK(g_save_snapshots == 3 && g_saved_owned[ITEM_SWINGSHOT] == 0);
    CHECK(*at(D->owned + ITEM_SWINGSHOT) == 0);
    *at(D->owned + ITEM_SWINGSHOT) = 1;
    ((void(*)(uint32_t))replacement(OPENRAC_RAC1_HOOK_Moby_Helga_Update))(0);
    CHECK(g_saved_owned[ITEM_SWINGSHOT] == 1); // real ownership survives
    *at(D->owned + ITEM_SWINGSHOT) = 0;
    const std::int64_t helga = location_id(LOC_GIVE, LEVEL_KERWAN, ITEM_SWINGSHOT);
    CHECK(frames_until([helga] { return g_checked.count(helga) != 0; }));

    // A gold bolt on Novalis, found by the tick's check.
    *at(D->gold_bolts + LEVEL_NOVALIS * 4 + 0) = 1;
    const std::int64_t bolt = location_id(LOC_GOLD, LEVEL_NOVALIS, 0);
    CHECK(bolt >= 0 && frames_until([bolt] { return g_checked.count(bolt) != 0; }));

    // A skill point the game sets, on either kind of disc's address: found by the tick's check.
    const std::uint32_t skills = ap_skill_flags_address(D->version);
    CHECK(skills != 0);
    *at(skills + 0x08) = 1;
    const std::int64_t skill = ap_skill_location_id(LEVEL_RILGAR, 0x08);
    CHECK(frames_until([skill] { return g_checked.count(skill) != 0; }));

    // Drek's ending scene on Veldin (return): the goal.
    set_level(LEVEL_VELDIN2);
    g_scene = 4;
    CHECK(frames_until([] { return g_goal; }));

    if (g_npc_mode) {
        const uint32_t old_gold_checks = get(D->save_tag) & 0x3FFu;
        put(D->save_tag, 0xA7500000u | old_gold_checks); // legacy gold-case save format
        const uint32_t npc_moby=0x1800000;
        int16_t cls=1144; std::memcpy(at(npc_moby+0xA6),&cls,2);
        set_level(LEVEL_BATALIA);
        *at(D->planets+LEVEL_GASPAR)=1; // acquired from elsewhere: NPC must still be purchasable
        auto deserter=(void(*)(uint32_t))replacement("Moby_BataliaDeserter_Update");
        const int purchases=g_npc_purchases;
        deserter(npc_moby);
        CHECK(g_npc_purchases==purchases+1 && *at(D->planets+LEVEL_GASPAR)==1);
        CHECK(g_serialized_planets[LEVEL_GASPAR]==1);
        CHECK((g_serialized_checks & (1u << (10+7))) != 0);
        CHECK((g_serialized_checks & 0x3FFu) == old_gold_checks);
        CHECK((g_serialized_checks & 0xFF000000u) == 0xA8000000u);
        CHECK(frames_until([] { return g_checked.count(ap_npc_id(7)) != 0; }));
        deserter(npc_moby);
        CHECK(g_npc_purchases==purchases+1); // receiving its coordinates never buys it twice
        cls=774; std::memcpy(at(npc_moby+0xA6),&cls,2);
        set_level(LEVEL_NOVALIS); *at(D->planets+LEVEL_ARIDIA)=0;
        ((void(*)(uint32_t))replacement("Moby_ThePlumber_Update"))(npc_moby);
        CHECK(*at(D->planets+LEVEL_ARIDIA)==0 && g_serialized_planets[LEVEL_ARIDIA]==0);
        CHECK(frames_until([] { return g_checked.count(ap_npc_id(0)) != 0; }));
        const int checks=get(D->save_tag);
        ((void(*)(int))replacement(ITEM_RANDOMIZER_HOOK_Save_NewGamePlus))(0);
        CHECK(get(D->save_tag)==checks); // challenge restart preserves NPC and gold-case checks
    } else {
        // Older APWorlds still give the direct NPC coordinates normally.
        const uint32_t npc_moby=0x1800000;
        const int16_t cls=774; std::memcpy(at(npc_moby+0xA6),&cls,2);
        set_level(LEVEL_NOVALIS); *at(D->planets+LEVEL_ARIDIA)=0;
        ((void(*)(uint32_t))replacement("Moby_ThePlumber_Update"))(npc_moby);
        CHECK(*at(D->planets+LEVEL_ARIDIA)==1);
    }

    if(g_items_mode) {
        CHECK(frames_until([] { return *at(special_base()) && *at(special_base()+5); }));
        const char* sources[5]={"rac1.moby.hoverboard_girl.update","rac1.moby.miner.update",
            "rac1.moby.moby1428.update","rac1.moby.nanotech_vendor.update","rac1.moby.pokitaru_vendor.update"};
        const int levels[5]={LEVEL_RILGAR,LEVEL_HOVEN,LEVEL_FLEET,LEVEL_ORXON,LEVEL_POKITARU};
        for(int i=0;i<5;++i) {
            set_level(levels[i]); g_menu_source=i;
            if(i==4) *at(special_base()+1)=1;
            const int gives=g_gives;
            ((void(*)(uint32_t))replacement(sources[i]))(0x100000);
            const int index=i==4 ? 5 : i;
            CHECK(g_menu_data[1] & (1u<<index));
            const auto id=ap_location_id(&rando_locations[menu_location_row(index)]);
            CHECK(frames_until([id] { return g_checked.count(id)!=0; }));
            CHECK(g_gives==gives); /* AP checks never grant the source's original item */
            if(i==0) CHECK(*at(special_base())==1); /* remote Zoomerator ownership survives */
            else if(i==4) CHECK(*at(D->owned+ITEM_PERSUADER)==0 && *at(special_base()+1)==0);
            else CHECK(*at(special_base()+menu_native_index(index))==0);
            if(i==3) CHECK(get(D->level+0x1C)==8); /* remote Ultra survives a shuffled Premium purchase */
        }
        CHECK(*at(special_base()+5)==1 && *at(special_base()+2)==0);
        // The record names the room too, so the save says its own seed wherever it goes.
        CHECK(frames_until([] { return g_menu_room.find("\"seed\":\"test-seed\"")!=std::string::npos; }));
        CHECK(g_menu_data[0]==0x4D495432u /* with the bolt packs paid */ && (g_menu_data[1] & 0x3Fu)!=0);

        // Two bolt packs of 1,000: paid once, the count kept in the save data.
        CHECK(frames_until([] { return g_menu_data[3] == 2; }));
        const int32_t paid = bolts_now();
        CHECK(paid >= 2000);
        g_menu_restore(nullptr);  // the same save loaded again: nothing paid twice
        int ticks = 0;
        frames_until([&ticks] { return ++ticks > 20; });
        CHECK(bolts_now() == paid && g_menu_data[3] == 2);

        // A bolt picked up counts 3 times; one the Metal Detector dug up, 10 times.
        auto collect = (void(*)(uint32_t))replacement(OPENRAC_RAC1_HOOK_Moby_CollectBolt);
        const uint32_t bolt = 0x1810000, buried = 0x1811000;
        std::memset(at(bolt), 0, 0x100);
        collect(bolt);
        CHECK(bolts_now() == paid + 15);
        const int16_t buried_class = 0x25D;
        std::memcpy(at(buried + 0xA6), &buried_class, 2);
        std::memcpy(at(bolt + 0xB8), &buried, 4);
        collect(bolt);
        CHECK(bolts_now() == paid + 15 + 50);
    }

    // Same-slot overwrite: a new game may replace an old seed only after a successful close.
    auto new_game = (void(*)())replacement(ITEM_RANDOMIZER_HOOK_Save_NewGame);
    auto update = (void(*)())replacement("rac1.save.update_state");
    new_game();
    const std::uint32_t mc = std::strcmp(D->version, "pal") == 0 ? 0x13D390u : 0x13D290u;
    const auto prepare_close = [&](int busy, int result) {
        put(mc + 0x14, 4); put(mc + 0xDC, 20); put(mc + 0xE0, 3);
        put(mc + 0xD4, busy); put(mc + 0xC4, result); put(mc + 0xCC, 0);
    };
    prepare_close(1, 0); update();
    CHECK(saved_book().find("old-seed") != std::string::npos); // polling is not success
    prepare_close(0, -1); update();
    CHECK(saved_book().find("old-seed") != std::string::npos); // failed close
    prepare_close(0, 0); update();
    CHECK(saved_book().find("4\ttest-seed\tRatchet") != std::string::npos);
    CHECK(g_save_updates == 3); // all paths still call the original

    unload();
    std::filesystem::remove(dir / "save-slots.tsv");
    std::filesystem::remove(dir);
    g_stop = true;
    server.join();
    close_socket(listener);
    std::printf(g_failures == 0 ? "load: ok\n" : "load: %d failed\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
