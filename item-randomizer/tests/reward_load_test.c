/* Production integration against a fake host; no preview/editor controls. */
#define main legacy_load_test_main
#include "load_test.c"
#undef main
#include "reward_api.h"
#include "reward_pools.h"
#include "npc_reward_text.h"
#include "special_item_visual.h"

static uint32_t data_words[3], data_size;
static openrac_frame_fn data_changed;
static int modern_gold = 0, animation_kind = -1, animation_item, animation_calls, animation_busy;
static int npc_purchases, case_purchases, source_demos, serialized, case_base = -1;
static uint8_t real_owned, real_gold;
static float hero_position[3] = {240, 130, 54.46f}, place_target[3], hero_yaw = 1.25f, place_yaw;
static int place_pending, places;
static openrac_moby_visual visual_rows[512];
static int visual_count;
static char detail_name[192], prompt[256];
static int selected_native, initialize_calls;

static uint8_t* gold_flag(int base) {
    return s_memory + (strcmp(D->version, "pal") == 0 ? 0x13E620u : 0x13E520u) + base;
}

static uint32_t global_mode(void) {
    return strcmp(D->version, "pal") == 0 ? 0x15F6A8u : 0x15F5C4u;
}

static uint32_t pool_word(void) {
    return strcmp(D->version, "pal") == 0 ? 0x160098u : 0x15FFD8u;
}

static int modern_setting(openrac_mod* mod, const char* key) {
    if (strcmp(key, "reward_models") == 0 || strcmp(key, "reward_text") == 0) {
        return 1;
    }
    if (strcmp(key, "shuffle_gold_weapons") == 0) {
        return modern_gold;
    }
    if (strcmp(key, "spoiler_log") == 0 || strcmp(key, "vendor_hints") == 0) {
        return 0;
    }
    return setting_bool(mod, key);
}

static int data_set(openrac_mod* mod, const void* bytes, uint32_t n) {
    (void)mod;
    CHECK(n == 12);
    memcpy(data_words, bytes, n);
    data_size = n;
    return OPENRAC_HOOK_OK;
}

static uint32_t data_get(openrac_mod* mod, void* out, uint32_t n) {
    (void)mod;
    if (out && n >= data_size) {
        memcpy(out, data_words, data_size);
    }
    return data_size;
}

static int data_watch(openrac_mod* mod, openrac_frame_fn fn, void* user) {
    (void)mod;
    (void)user;
    data_changed = fn;
    return OPENRAC_HOOK_OK;
}

static int visuals(openrac_mod* mod, const openrac_moby_visual* rows, int n) {
    (void)mod;
    CHECK(n <= 512);
    memcpy(visual_rows, rows, n * sizeof *rows);
    visual_count = n;
    return OPENRAC_HOOK_OK;
}

static openrac_gaddr guest_text(openrac_mod* mod, const char* text) {
    (void)mod;
    snprintf((char*)s_memory + 0x1F8000, 1024, "%s", text);
    return 0x1F8000;
}

static uint32_t tint(openrac_mod* mod, uint32_t rgb) {
    (void)mod;
    (void)rgb;
    return UINT32_MAX;
}

static int pickup(openrac_mod* mod, int kind, int item) {
    (void)mod;
    if (kind < 0) {
        return animation_busy;
    }
    animation_kind = kind;
    animation_item = item;
    ++animation_calls;
    return kind ? 1 : 0;
}

static int pose(openrac_pose* p) {
    p->level = get32(s_memory + D->level);
    p->health = 3;
    memcpy(p->position, hero_position, 12);
    p->rotation[2] = hero_yaw;
    return OPENRAC_HOOK_OK;
}

static int place(openrac_mod* mod, const float* p, float yaw, uint32_t flags) {
    (void)mod;
    (void)flags;
    memcpy(place_target, p, 12);
    place_yaw = yaw;
    place_pending = 1;
    ++places;
    return OPENRAC_HOOK_OK;
}

static void apply_place(void) {
    if (place_pending) {
        memcpy(hero_position, place_target, 12);
        hero_yaw = place_yaw;
        place_pending = 0;
    }
}

static int test_world;
static int no_mobys(openrac_moby* rows, int n) {
    if (test_world && rows && n > 0) { memset(rows,0,sizeof *rows);rows[0].size=sizeof *rows;rows[0].slot=0; }
    return test_world;
}

static void original_initialize(void) {
    ++initialize_calls;
    uint8_t* menu = s_memory + D->vendor_menu;
    selected_native =
        get32(menu + VENDOR_ENTRIES + get32(menu + VENDOR_CURSOR) * VENDOR_ENTRY_SIZE);
    set32(menu + 0x20, 0x1A0000);
    for (int i = 1; i < 4; ++i) {
        int16_t cls = (int16_t)(0x500 + selected_native);
        memcpy(s_memory + 0x1A0000 + i * 0x100 + 0xA6, &cls, 2);
    }
}

static uint32_t original_text(int id) {
    (void)id;
    strcpy((char*)s_memory + 0x1F7000, "Buy Infobot for 500 bolts");
    return 0x1F7000;
}

static int original_dialog(uint32_t moby, uint32_t request) {
    (void)moby;
    (void)request;
    uint32_t p = ((uint32_t (*)(int))hook_named("rac1.text.msg_string"))(999);
    snprintf(prompt, sizeof prompt, "%s", s_memory + p);
    return 1;
}

static void original_details(void) {
    uint8_t* menu = s_memory + D->vendor_menu;
    int item = get32(menu + VENDOR_ENTRIES + get32(menu + VENDOR_CURSOR) * VENDOR_ENTRY_SIZE);
    int id = get32(s_memory + (strcmp(D->version, "pal") == 0 ? 0x1864D0 : 0x1863D0) + item * 0x4C);
    uint32_t p = ((uint32_t (*)(int))hook_named("rac1.text.msg_string"))(id);
    snprintf(detail_name, sizeof detail_name, "%s", s_memory + p);
}

static int original_icon(int icon, int frame) {
    return icon * 10 + frame;
}

static void no_args(void) {}

static void no_sprite(int a, int b, int c, int d, int e, int f) {
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    (void)e;
    (void)f;
}

static void original_demo(uint32_t moby, int item) {
    (void)moby;
    (void)item;
    ++source_demos;
}

static void original_serialize(uint32_t buffer) {
    (void)buffer;
    ++serialized;
    if (case_base >= 0) {
        CHECK(s_memory[D->owned + case_base] == real_owned);
        CHECK(*gold_flag(case_base) == real_gold);
        CHECK(data_words[2] & (1u << rando_gold_index(case_base)));
    }
}

static void original_npc(uint32_t moby) {
    int16_t cls;
    memcpy(&cls, s_memory + moby + 0xA6, 2);
    int index = -1;
    for (int i = 0; i < 13; ++i) {
        if (k_rando_npcs[i].oclass == cls && k_rando_npcs[i].level == get32(s_memory + D->level)) {
            index = i;
        }
    }
    CHECK(index >= 0);
    int planet = k_rando_npcs[index].planet;
    if (!s_memory[D->planets + planet]) {
        ++npc_purchases;
        ((void (*)(int))hook_named(OPENRAC_RAC1_HOOK_Planet_Unlock))(planet);
        ((void (*)(uint32_t))hook_named("rac1.save.serialize"))(0x1F0000);
    }
}

static void original_case(uint32_t moby) {
    int16_t cls;
    memcpy(&cls, s_memory + moby + 0xA6, 2);
    if (cls != 304) {
        return;
    }
    uint32_t vars = (uint32_t)get32(s_memory + moby + 0x78);
    int slot = get32(s_memory + vars + 0x40);
    int base = get32(s_memory + (strcmp(D->version, "pal") == 0 ? 0x1DEDE0 : 0x1DEB10) + slot * 4);
    CHECK(s_memory[D->owned + base] == 1);
    if (*gold_flag(base)) {
        return;
    }
    CHECK(((int (*)(void))hook_named("rac1.gold_bolt.count_unspent"))() >= 4);
    ++case_purchases;
    *gold_flag(base) = 1;
    ((void (*)(uint32_t, int))hook_named("GoldCase_StartDemo"))(moby, base);
    ((void (*)(uint32_t))hook_named("rac1.save.serialize"))(0x1F0000);
}

/* Blarg's Hydrodisplacer pickup script (Moby_Tresspasser_Update): GiveItem, then its own banner of
 * the vanilla item. */
static void original_pickup_script(uint32_t moby) {
    (void)moby;
    ((void (*)(int32_t, int32_t))hook_named(OPENRAC_RAC1_HOOK_Item_Give))(ITEM_HYDRODISPLACER, 0);
    memcpy(s_memory + D->banner_text, "Hydrodisplacer", 15);
    set32(s_memory + D->banner_ticks, 240);
}

static int modern_hook(
    openrac_mod* mod, const char* name, const char* sig, void* replacement, void** original
) {
    int result = host_hook(mod, name, sig, replacement, original);
    if (result != OPENRAC_HOOK_OK) {
        return result;
    }
    for (int i = 0; i < 13; ++i) {
        if (strcmp(name, k_rando_npcs[i].hook) == 0) {
            *original = (void*)original_npc;
        }
    }
    if (strcmp(name, "Moby_GoldWeaponCase_Update") == 0) {
        *original = (void*)original_case;
    }
    if (strcmp(name, "GoldCase_StartDemo") == 0) {
        *original = (void*)original_demo;
    }
    if (strcmp(name, "rac1.save.serialize") == 0) {
        *original = (void*)original_serialize;
    }
    if (strcmp(name, "rac1.gold_bolt.count_unspent") == 0) {
        *original = (void*)game_count;
    }
    if (strcmp(name, "rac1.vendor.initialize_selected") == 0) {
        *original = (void*)original_initialize;
    }
    if (strcmp(name, "rac1.vendor.draw_icons") == 0) {
        *original = (void*)no_args;
    }
    if (strcmp(name, "rac1.vendor.draw_details") == 0) {
        *original = (void*)original_details;
    }
    if (strcmp(name, "rac1.ui.sprite.draw") == 0) {
        *original = (void*)no_sprite;
    }
    if (strcmp(name, "rac1.ui.icon_frame") == 0) {
        *original = (void*)original_icon;
    }
    if (strcmp(name, "rac1.npc.try_dialog") == 0) {
        *original = (void*)original_dialog;
    }
    if (strcmp(name, "rac1.text.msg_string") == 0) {
        *original = (void*)original_text;
    }
    if (strcmp(name, "Moby_Tresspasser_Update") == 0) {
        *original = (void*)original_pickup_script;
    }
    return result;
}

static int reward_kind(rando_reward r, int* item) {
    *item = 0;
    if (r.kind == REWARD_GOLD_BOLT) {
        return 1;
    }
    if (r.kind == REWARD_PLANET) {
        *item = r.value;
        return 3;
    }
    if (r.kind == REWARD_GOLD_WEAPON) {
        *item = r.value;
        return 2;
    }
    if (r.kind == REWARD_ITEM && r.value >= ITEM_SUCK_CANNON && r.value <= ITEM_DECOY_GLOVE
        && r.value != ITEM_SWINGSHOT && r.value != ITEM_HYDRODISPLACER) {
        *item = r.value;
        return 2;
    }
    return 0;
}

static void finish_sequence(int kind, int item, int before, int centered) {
    for (int i = 0; i < 8 && animation_calls == before; ++i) {
        s_frame(NULL);
        apply_place();
    }
    CHECK(animation_calls == before + 1 && animation_kind == kind && animation_item == item);
    if (kind && centered) {
        int at = places;
        animation_busy = 1;
        s_frame(NULL);
        CHECK(places == at);
        animation_busy = 0;
    }
    for (int i = 0; i < 3; ++i) {
        s_frame(NULL);
        apply_place();
    }
}

int main(int argc, char** argv) {
    CHECK(argc > 1);
    s_memory = (uint8_t*)calloc(1, MEMORY_SIZE);
    CHECK(s_memory);
    D = &k_rando_discs[argc > 2 && strcmp(argv[2], "ntsc") == 0 ? 1 : 0];
    s_seed = "reward-integration";
    s_keep_start = 1;
    char dir[100];
    snprintf(dir, sizeof dir, "item-reward-integration-%s", D->version);
    set_env("OPENRAC_MOD_DATA_DIR", dir);
    void* lib = open_library(argv[1]);
    CHECK(lib);
    openrac_mod_load_fn load = (openrac_mod_load_fn)symbol(lib, OPENRAC_MOD_LOAD);
    CHECK(load);
    reward_visual_api ext;
    memset(&ext, 0, sizeof ext);
    openrac_api* api = reward_visual_base(&ext);
    *api = make_api("rac1", D->version);
    api->size = sizeof ext;
    api->api_minor = 22;
    api->setting_bool = modern_setting;
    api->hook = modern_hook;
    api->hero_pose = pose;
    api->hero_place = place;
    api->moby_list = no_mobys;
    reward_save_api* save = (reward_save_api*)api;
    save->save_data_set = data_set;
    save->save_data_get = data_get;
    save->on_save_data = data_watch;
    ext.moby_visuals = visuals;
    ext.guest_text = guest_text;
    ext.sprite_tint = tint;
    ext.pickup_animation = pickup;
    set32(s_memory + D->level, LEVEL_NOVALIS);
    memset(s_memory + D->vendor_stock, 0xFF, VENDOR_STOCK_SIZE);
    CHECK(load(api, (openrac_mod*)1) == 0);
    CHECK(s_failed[0] == 0 && data_changed);
    rando_options options = {s_seed, 1, 1, 1, 1, 1, 1, "standard", modern_gold, 1};
    rando_settings settings;
    rando_plan plan;
    rando_settings_of(&options, NULL, 1, &settings);
    CHECK(rando_solve(&settings, &plan) == 0);
    char code[RANDO_CODE_SIZE];
    rando_encode(&settings, code);
    set_tag_word(rando_seed_tag(code));
    /* Kalebo's rail pickup grants its reward without animation or hero placement. */
    {
        const uint32_t moby=0x180000, vars=0x181000;
        const int16_t cls=1134;
        set32(s_memory+D->level,LEVEL_KALEBO);
        memcpy(s_memory+moby+0xA6,&cls,2);set32(s_memory+moby+MOBY_PVARS,vars);
        set32(s_memory+vars,1);s_memory[moby+0x20]=1;
        memcpy(s_memory+moby+0x10,hero_position,12);
        s_memory[D->gold_bolts+LEVEL_KALEBO*4+1]=0;
        const int before=animation_calls, before_places=places;
        ((void(*)(uint32_t))hook_named("rac1.moby.gold_bolt.update"))(moby);
        for(int i=0;i<3;++i)s_frame(NULL);
        CHECK(s_memory[D->gold_bolts+LEVEL_KALEBO*4+1]==1);
        CHECK(s_memory[moby+0x20]==0xFD);
        CHECK(animation_calls==before&&places==before_places);
    }
    /* Both Blarg reward props use their canonical randomized model, including scenes. */
    {
        const uint32_t moby=0x180000, vars=0x181000;
        const uint32_t table=!strcmp(D->version,"pal")?0x179BC0u:0x179AC0u;
        for(int item=0;item<RANDO_ITEM_COUNT;++item) set32(s_memory+table+item*0x4C+0x10,0x600+item);
        set32(s_memory+pool_word(),moby);set32(s_memory+D->level,LEVEL_BLARG);
        set32(s_memory+moby+MOBY_PVARS,vars);set32(s_memory+vars+INFOBOT_PLANET,LEVEL_RILGAR);
        s_memory[moby+MOBY_MISSION]=15; // a spawned infobot need not carry canonical mission 0
        test_world=1;
        for(int prop=0;prop<2;++prop){
            const int16_t cls=prop?750:1016;memcpy(s_memory+moby+0xA6,&cls,2);
            int row=prop?rando_npc_row(3):location_of(LOC_GIVE,LEVEL_BLARG,ITEM_HYDRODISPLACER);
            CHECK(row>=0&&plan.shuffled[row]);rando_reward reward=plan.reward[row];
            char label[160];rando_reward_name(reward,label,sizeof label);int icon,frame;
            int expected=special_item_visual(label,&icon,&frame);
            if(expected<0) expected=reward.kind==REWARD_PLANET?750:
                reward.kind==REWARD_ITEM?(reward.value==ITEM_HELI_PACK?607:reward.value==ITEM_DRONE_DEVICE?479:0x600+reward.value):
                reward.kind==REWARD_GOLD_WEAPON?0x5B0+rando_gold_index(reward.value):1134;
            for(int scene=0;scene<2;++scene){
                s_phase=scene?OPENRAC_PLAY_SCENE:OPENRAC_PLAY_PLAYING;s_frame(NULL);
                CHECK(expected==cls?visual_count==0:visual_count==1&&visual_rows[0].moby==moby&&visual_rows[0].oclass==expected);
            }
        }
        test_world=0;set32(s_memory+pool_word(),0);s_phase=OPENRAC_PLAY_PLAYING;
    }
    /* Blarg's pickup script shows its own banner of the Hydrodisplacer: the reward's is written over
     * it at once, and kept over what the script writes again. */
    {
        set32(s_memory+D->level,LEVEL_BLARG);
        set32(s_memory+D->banner_ticks,0);
        s_frame(NULL);
        ((void(*)(uint32_t))hook_named("Moby_Tresspasser_Update"))(0x180000);
        s_frame(NULL);
        const char* banner=(const char*)s_memory+D->banner_text;
        CHECK(strcmp(banner,"Hydrodisplacer")!=0&&banner[0]==0x0C);
        char shown[96];strcpy(shown,banner);
        memcpy(s_memory+D->banner_text,"Hydrodisplacer",15);
        s_frame(NULL);
        CHECK(strcmp(banner,shown)==0);
    }
    /* Drek's Fleet's CodeBot pickup (1428) shows its reward only when the Items pool shuffles it;
     * with it off (this test's settings) the CodeBot is its own reward and keeps its model. */
    {
        const uint32_t moby=0x180000;
        const int16_t cls=1428;
        const int row=location_of(LOC_SPECIAL,LEVEL_FLEET,SPECIAL_CODEBOT);
        CHECK(row>=0&&!plan.shuffled[row]);
        set32(s_memory+pool_word(),moby);set32(s_memory+D->level,LEVEL_FLEET);
        memcpy(s_memory+moby+0xA6,&cls,2);
        test_world=1;s_frame(NULL);
        CHECK(visual_count==0);
        test_world=0;set32(s_memory+pool_word(),0);
    }
    /* Collection messages resolve the canonical reward even after shuttle travel. */
    {
        uint32_t (*message)(int) = (uint32_t (*)(int))hook_named("rac1.text.msg_string");
        const int blarg = rando_npc_row(3);
        CHECK(blarg >= 0 && plan.shuffled[blarg]);
        char label[160], expected[192];
        rando_reward r = plan.reward[blarg];
        if (r.kind == REWARD_PLANET) snprintf(label, sizeof label, "%s Coordinates", rando_planet_name(r.value));
        else if (r.kind == REWARD_GOLD_BOLT) snprintf(label, sizeof label, "Gold Bolt");
        else rando_reward_name(r, label, sizeof label);
        snprintf(expected, sizeof expected, "Collected %s", label);
        set32(s_memory + D->level, LEVEL_RILGAR);
        CHECK(strcmp((char*)s_memory + message(0x177B), expected) == 0);
        CHECK(strcmp((char*)s_memory + message(0x7FFF), "Buy Infobot for 500 bolts") == 0);
        const int quartu = rando_npc_row(11);
        CHECK(quartu >= 0 && plan.shuffled[quartu]);
        r = plan.reward[quartu];
        if (r.kind == REWARD_PLANET) snprintf(label, sizeof label, "%s Coordinates", rando_planet_name(r.value));
        else if (r.kind == REWARD_GOLD_BOLT) snprintf(label, sizeof label, "Gold Bolt");
        else rando_reward_name(r, label, sizeof label);
        snprintf(expected, sizeof expected, "Collected %s", label);
        CHECK(strcmp((char*)s_memory + message(0x3AA1), expected) == 0);
        set32(s_memory + D->level, LEVEL_QUARTU);
        char actual[120], wanted[120], prompt_label[192];
        rando_reward_name(r, prompt_label, sizeof prompt_label);
        npc_label_between(wanted, "Transform into Giant Clank - Reward: ", prompt_label, "");
        npc_reward_wrap(wanted);
        snprintf(actual, sizeof actual, "%s", (char*)s_memory + message(0x3AA4));
        CHECK(strcmp(actual, wanted) == 0);
        const uint32_t before_checks = data_words[2];
        data_words[0] = 0x52465231u;
        data_words[1] = rando_seed_tag(code);
        data_words[2] = before_checks | (1u << (10 + 11));
        data_size = sizeof data_words;
        CHECK(strcmp((char*)s_memory + message(0x3AA4), "Buy Infobot for 500 bolts") == 0);
        data_words[2] = before_checks;
        // The inverse transformation and Veldin pad keep their native hints.
        CHECK(strcmp((char*)s_memory + message(0x3AA5), "Buy Infobot for 500 bolts") == 0);
        set32(s_memory + D->level, LEVEL_VELDIN2);
        CHECK(strcmp((char*)s_memory + message(0x3AA4), "Buy Infobot for 500 bolts") == 0);
    }
    /* Every coordinate can already be owned without spending its NPC check. */
    memset(s_memory + D->planets, 1, LEVEL_COUNT);
    for (int i = 0; i < 13; ++i) {
        uint32_t moby = 0x180000;
        int16_t cls = (int16_t)k_rando_npcs[i].oclass;
        memcpy(s_memory + moby + 0xA6, &cls, 2);
        set32(s_memory + D->level, k_rando_npcs[i].level);
        ((int (*)(uint32_t, uint32_t))hook_named("rac1.npc.try_dialog"))(moby, 0);
        CHECK(strstr(prompt, "Buy ") && strstr(prompt, " for 500 bolts"));
        if (i == 0) {
            /* With a dialog request the NPC reward text owns the prompt: it names the selected
             * entry once, and the reward presentation leaves every other text alone. */
            const uint32_t request = 0x1F6000, entries = 0x1F6800;
            const int16_t index = 0;
            uint16_t entry = 999;
            set32(s_memory + request + 0x3C, entries);
            memcpy(s_memory + request + 0x36, &index, 2);
            memcpy(s_memory + entries, &entry, 2);
            ((int (*)(uint32_t, uint32_t))hook_named("rac1.npc.try_dialog"))(moby, request);
            /* HUD wrapping inserts byte 1 between words. */
            for (char* c = prompt; *c; ++c) if (*c == 1) *c = ' ';
            CHECK(strstr(prompt, " for 500 bolts") && strcmp(prompt, "Buy Infobot for 500 bolts"));
            entry = 998;
            memcpy(s_memory + entries, &entry, 2);
            ((int (*)(uint32_t, uint32_t))hook_named("rac1.npc.try_dialog"))(moby, request);
            CHECK(strcmp(prompt, "Buy Infobot for 500 bolts") == 0);
        }
        /* Umbris: collect the infobot before the NPC. Blarg exercises NPC-first below. */
        if (i == 5) {
            const uint32_t bot = 0x182000, pvars = 0x183000;
            set32(s_memory + bot + MOBY_PVARS, pvars);
            set32(s_memory + pvars + INFOBOT_PLANET, k_rando_npcs[i].planet);
            s_memory[bot + MOBY_MISSION] = 3;
            s_unlock_hook = (openrac_rac1_Planet_Unlock)hook_named("Planet_Unlock");
            ((void (*)(uint32_t))hook_named("Moby_Infobot_Update"))(bot);
            CHECK(data_words[2] & (1u << (10 + i)));
        }
        int before = npc_purchases;
        const int expected = before + (i == 5 ? 0 : 1);
        ((void (*)(uint32_t))hook_named(k_rando_npcs[i].hook))(moby);
        CHECK(npc_purchases == expected && (data_words[2] & (1u << (10 + i))));
        ((void (*)(uint32_t))hook_named(k_rando_npcs[i].hook))(moby);
        CHECK(npc_purchases == expected);
    }
    for (int index = 0; index < RANDO_NPC_COUNT; ++index) {
        const int row = rando_npc_row(index);
        const int mission = rando_infobot_mission(&rando_locations[row]);
        if (mission < 0) continue;
        const uint32_t moby = 0x180000, pvars = 0x181000;
        set32(s_memory + D->level, k_rando_npcs[index].level);
        set32(s_memory + moby + MOBY_PVARS, pvars);
        set32(s_memory + pvars + INFOBOT_PLANET, k_rando_npcs[index].planet);
        s_memory[moby + MOBY_MISSION] = (uint8_t)mission;
        s_memory[moby + 0x20] = 8;
        const uint32_t before = data_words[2];
        ((void (*)(uint32_t))hook_named("Moby_Infobot_Update"))(moby);
        CHECK(s_memory[moby + 0x20] == 0xFD);
        CHECK(data_words[2] == before && animation_calls == 0);
    }
    CHECK((data_words[2] & 0x3FFu) == 0 && animation_calls == 0);
    /* Blarg's shuttle infobot as the game spawns it, its mission not the location's: touched after the
     * shuttle gave its reward, it plays that reward's sequence, not Rilgar's movie, and goes. */
    {
        int index = -1;
        for (int i = 0; i < RANDO_NPC_COUNT; ++i) {
            if (k_rando_npcs[i].level == LEVEL_BLARG && k_rando_npcs[i].planet == LEVEL_RILGAR) index = i;
        }
        const int row = index >= 0 ? rando_npc_row(index) : -1;
        CHECK(row >= 0 && plan.shuffled[row]);
        const uint32_t moby = 0x180000, pvars = 0x181000;
        set32(s_memory + D->level, LEVEL_BLARG);
        set32(s_memory + moby + MOBY_PVARS, pvars);
        set32(s_memory + pvars + INFOBOT_PLANET, LEVEL_RILGAR);
        s_memory[moby + MOBY_MISSION] = 15;
        s_memory[moby + 0x20] = 8;
        s_memory[D->planets + LEVEL_RILGAR] = 0;
        int item;
        const int kind = reward_kind(plan.reward[row], &item);
        const int before = animation_calls;
        ((void (*)(uint32_t))hook_named("Moby_Infobot_Update"))(moby);
        CHECK(s_memory[moby + 0x20] == 0xFD && s_memory[D->planets + LEVEL_RILGAR] == 0);
        finish_sequence(kind, item, before, 0);
    }
    /* Vendor monitor text/models, original purchase rows, and last purchase on exit. */
    set32(s_memory + D->level, LEVEL_NOVALIS);
    for (int item = 0; item < RANDO_ITEM_COUNT; ++item) {
        uint32_t info = (strcmp(D->version, "pal") == 0 ? 0x1864D0 : 0x1863D0) + item * 0x4C;
        set32(s_memory + info, 1000 + item);
        uint32_t cls = (strcmp(D->version, "pal") == 0 ? 0x179BC0 : 0x179AC0) + item * 0x4C;
        set32(s_memory + cls + 0x10, item == ITEM_DRONE_DEVICE ? 483 : 0x500 + item);
        uint16_t icon = (uint16_t)(0xEA60 + item);
        memcpy(s_memory + cls + 0x38, &icon, 2);
    }
    /* Empty menu, invalid cursor and consumed selection cannot call retail initialization. */
    uint8_t* empty_menu = s_memory + D->vendor_menu;
    const int calls_before = initialize_calls;
    set32(empty_menu + VENDOR_COUNT, 0);
    set32(empty_menu + VENDOR_CURSOR, 0);
    ((void (*)(void))hook_named("rac1.vendor.initialize_selected"))();
    set32(empty_menu + VENDOR_COUNT, 1);
    for (int cursor = -1; cursor <= 1; cursor += 2) {
        set32(empty_menu + VENDOR_CURSOR, cursor);
        ((void (*)(void))hook_named("rac1.vendor.initialize_selected"))();
    }
    set32(empty_menu + VENDOR_CURSOR, 0);
    set32(empty_menu + VENDOR_ENTRIES, -1);
    ((void (*)(void))hook_named("rac1.vendor.initialize_selected"))();
    CHECK(initialize_calls == calls_before);
    int vendor_before = animation_calls, vendor_count = 0, pending_kind = 0, pending_item = 0;
    for (size_t row = 0; row < rando_location_count; ++row) {
        if (rando_locations[row].kind == LOC_VENDOR && plan.shuffled[row]) {
            int source = rando_locations[row].key;
            uint8_t* menu = s_memory + D->vendor_menu;
            s_phase = OPENRAC_PLAY_MENU;
            set32(s_memory + global_mode(), 5);
            set32(menu + VENDOR_CURSOR, 0);
            set32(menu + VENDOR_COUNT, 1);
            set32(menu + VENDOR_ENTRIES, source);
            set32(menu + VENDOR_ENTRIES + 4, 0);
            ((void (*)(void))hook_named("rac1.vendor.initialize_selected"))();
            CHECK(get32(menu + VENDOR_ENTRIES) == source);
            s_frame(NULL);
            /* A native preview already using the reward mesh needs no override.
             * Check the effective geometry, not the number of submissions. */
            const rando_reward reward = plan.reward[row];
            int expected = 0x46E;
            if (reward.kind == REWARD_ITEM) {
                expected = reward.value == ITEM_HELI_PACK      ? 607
                           : reward.value == ITEM_DRONE_DEVICE ? 479
                                                               : 0x500 + reward.value;
            } else if (reward.kind == REWARD_GOLD_WEAPON) {
                expected = 0x5B0 + rando_gold_index(reward.value);
            } else if (reward.kind == REWARD_PLANET) {
                expected = 0x2EE;
            } else if (reward.kind == REWARD_SPECIAL) {
                int icon, frame;
                expected = special_item_visual(rando_special_name(reward.value), &icon, &frame);
            }
            for (int panel = 1; panel <= 3; panel += 2) {
                const uint32_t address = 0x1A0000 + panel * 0x100;
                int16_t native;
                memcpy(&native, s_memory + address + 0xA6, sizeof native);
                int effective = native;
                for (int v = 0; v < visual_count; ++v) {
                    if (visual_rows[v].moby == address) effective = visual_rows[v].oclass;
                }
                CHECK(effective == expected);
            }
            ((void (*)(void))hook_named("rac1.vendor.draw_details"))();
            CHECK(strcmp(detail_name, "Buy Infobot for 500 bolts") != 0);
            game_buy(
                (openrac_rac1_Item_Give)hook_named(OPENRAC_RAC1_HOOK_Item_Give),
                (openrac_rac1_Vendor_BuildItemList)
                    hook_named(OPENRAC_RAC1_HOOK_Vendor_BuildItemList),
                0
            );
            CHECK(get32(menu + VENDOR_LAST_BOUGHT) == -1);
            pending_kind = reward_kind(plan.reward[row], &pending_item);
            ++vendor_count;
            if (vendor_count == 1) {
                continue;
            }
            CHECK(animation_calls == vendor_before);
            s_phase = OPENRAC_PLAY_PLAYING;
            set32(s_memory + global_mode(), 0);
            finish_sequence(pending_kind, pending_item, vendor_before, 0);
            vendor_before = animation_calls;
        }
    }
    CHECK(vendor_count == 11);
    CHECK((data_words[2] >> 10) == 0x1FFFu && serialized >= RANDO_NPC_COUNT - 1);
    uint32_t checks = data_words[2];
    data_changed(NULL);
    CHECK(data_words[2] == checks);
    ((void (*)(int))hook_named(ITEM_RANDOMIZER_HOOK_Save_NewGamePlus))(0);
    CHECK(data_words[2] == checks);
    ((void (*)(void))hook_named(ITEM_RANDOMIZER_HOOK_Save_NewGame))();
    CHECK(data_words[2] == 0);
    free(s_memory);
#if defined(_WIN32)
    _rmdir(dir);
#else
    rmdir(dir);
#endif
    printf(
        "reward integration %s: NPC checks, vendor presentation, cases, currency and return "
        "placement passed\\n",
        D->version
    );
    return 0;
}
