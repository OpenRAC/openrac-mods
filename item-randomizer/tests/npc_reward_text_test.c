/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdarg.h>

#include "npc_reward_text.h"
#include "npc_text_api.h"
#include "openrac/openrac_mod.h"
static uint8_t memory[0x10000];
static const openrac_api* s_api;
static openrac_mod* s_mod;
static int level = 3, enabled = 1, fail_copy, nested, hook_count;

/* Retail formats runtime prompt strings, including escaped item/player names. */
static void format_prompt(char* out, size_t size, const char* format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(out, size, format, args);
    va_end(args);
}

static int current_level(void) {
    return level;
}

static int32_t get32(const uint8_t* p) {
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}

static void log_line(int level_, const char* text) {
    (void)level_;
    (void)text;
}

static int npc_reward_label(const npc_reward_source* source, char* out, size_t size) {
    if (!enabled) {
        return 0;
    }
    if (source->kind == REWARD_SPECIAL) {
        assert(source->cls == 1326 && source->level == LEVEL_ORXON);
        snprintf(
            out,
            size,
            "%s",
            source->value == SPECIAL_PREMIUM_NANOTECH ? "Premium reward 100%" : "Ultra reward 100%"
        );
        return 1;
    }
    snprintf(
        out, size, "%s", source->cls == 890 ? "Gold Bolt for Helga" : "Swingshot 100% for Player %s"
    );
    return 1;
}

/* What a place gave, once had: "the Heli-Pack" for Qwark's PDA, else the place's class. */
static int given = 1;
static int npc_given_label(const npc_reward_source* source, char* out, size_t size) {
    if (!enabled || !given) {
        return 0;
    }
    if (source->level == LEVEL_OLTANIS) {
        assert(source->cls == 851 && source->value == ITEM_PDA);
        snprintf(out, size, "%s", "the Heli-Pack");
    } else {
        snprintf(out, size, "class %d", source->cls);
    }
    return 1;
}

typedef struct {
    const char* version;
} fake_disc;
static const fake_disc k_ntsc = {"ntsc"}, k_pal = {"pal"};
static const fake_disc* s_disc = &k_ntsc;

static int32_t native_try(uint32_t, uint32_t);

static uint32_t native_message(int32_t id) {
    (void)id;
    return 0x100;
}

static uint32_t copy_text(openrac_mod* mod, const char* text) {
    (void)mod;
    if (fail_copy) {
        return 0;
    }
    strcpy((char*)memory + 0x1000, text);
    return 0x1000;
}

static int hook(openrac_mod* mod, const char* name, const char* sig, void* fn, void** out) {
    (void)mod;
    (void)sig;
    (void)fn;
    ++hook_count;
    *out = strcmp(name, "rac1.text.msg_string") == 0 ? (void*)native_message : (void*)native_try;
    return OPENRAC_HOOK_OK;
}

#include "npc_reward_text.inc"

static int32_t native_try(uint32_t moby, uint32_t request) {
    (void)moby;
    (void)request;
    uint32_t a = npc_reward_message(42);
    assert(a == (enabled && !fail_copy ? 0x1000u : 0x100u));
    assert(npc_reward_message(43) == 0x100); /* subtitles/unrelated UI */
    if (nested) {
        nested = 0;
        npc_reward_try(0x3100, 0x2000);
        assert(s_npc_text_source->cls == 909);
        assert(npc_reward_message(42) == 0x1000);
        assert(strstr((char*)memory + 0x1000, "Swingshot"));
    }
    return 7;
}

static void flatten(char* text) {
    for (; *text; ++text) {
        if (*text == 1) {
            *text = ' ';
        }
    }
}

static int show_reward_text = 1;

static int reward_text_setting(openrac_mod* mod, const char* key) {
    (void)mod;
    assert(strcmp(key, "reward_text") == 0);
    return show_reward_text;
}

int main(void) {
    npc_text_api host = {0};
#if OPENRAC_MOD_API_MINOR < 22
    openrac_api* base = &host.base;
#else
    openrac_api* base = &host;
#endif
    base->size = sizeof host;
    base->api_minor = 22;
    base->memory = memory;
    base->hook = hook;
    base->setting_bool = reward_text_setting;
    host.guest_text = copy_text;
    s_api = base;
    /* No read beyond an older host, including a claimed version with a short table. */
    base->api_minor = 21;
    assert(!npc_text_allocator(base));
    base->api_minor = 22;
    base->size = offsetof(npc_text_api, guest_text) - 1;
    assert(!npc_text_allocator(base));
    base->size = sizeof host;
    assert(npc_text_allocator(base) == copy_text);
    show_reward_text = 0;
    npc_reward_text_hooks();
    assert(hook_count == 0);
    show_reward_text = 1;
    npc_reward_text_hooks();
    assert(hook_count == 2);
    const int32_t entries = 0x4000;
    const uint16_t msg = 42, al = 909, helga = 890;
    memcpy(memory + 0x203C, &entries, 4);
    memcpy(memory + 0x4000, &msg, 2);
    memcpy(memory + 0x30A6, &al, 2);
    strcpy((char*)memory + 0x100, "# Buy Heli-Pack for %d bolts");
    assert(npc_reward_try(0x3000, 0x2000) == 7);
    char formatted[256];
    format_prompt(formatted, sizeof formatted, (char*)memory + 0x1000, 1000);
    flatten(formatted);
    assert(strstr(formatted, "Buy Swingshot 100% for Player %s for 1000 bolts"));
    assert(!s_npc_text_request && !s_npc_text_source);
    assert(npc_reward_message(42) == 0x100); /* outside interaction scope */
    enabled = 0;
    npc_reward_try(0x3000, 0x2000);
    enabled = 1;
    fail_copy = 1;
    npc_reward_try(0x3000, 0x2000);
    fail_copy = 0;
    /* Nested callbacks restore the outer NPC instead of leaking another reward. */
    memcpy(memory + 0x31A6, &helga, 2); /* nested host below uses another class */
    nested = 1;
    npc_reward_try(0x3000, 0x2000);
    level = LEVEL_RILGAR;
    const uint16_t race_starter = 918;
    memcpy(memory + 0x30A6, &race_starter, 2);
    strcpy((char*)memory + 0x100, "\x12 Enter race");
    assert(npc_reward_try(0x3000, 0x2000) == 7);
    format_prompt(formatted, sizeof formatted, (char*)memory + 0x1000);
    flatten(formatted);
    assert(strcmp(formatted, "\x12 Enter race - Reward: Swingshot 100% for Player %s") == 0);
    enabled = 0;
    npc_reward_try(0x3000, 0x2000);
    enabled = 1;
    const uint16_t bouncer = 919;
    memcpy(memory + 0x30A6, &bouncer, 2);
    strcpy((char*)memory + 0x100, "\x12 Bribe Bouncer with 4,000 bolts");
    assert(npc_reward_try(0x3000, 0x2000) == 7);
    format_prompt(formatted, sizeof formatted, (char*)memory + 0x1000);
    flatten(formatted);
    assert(
        strcmp(formatted, "\x12 Bribe Bouncer with 4,000 bolts to get Swingshot 100% for Player %s")
        == 0
    );
    level = LEVEL_ORXON;
    assert(!s_npc_text_request && !s_npc_text_source);
    for (int ultra = 0; ultra < 2; ++ultra) {
        const int offer = ultra ? 0x271F : 0x271E;
        const int warning = ultra ? 0x2721 : 0x2720;
        strcpy(
            (char*)memory + 0x100,
            ultra ? "# Buy Ultra Nanotech for 30,000 bolts"
                  : "# Buy Premium Nanotech for 4,000 bolts"
        );
        assert(npc_reward_message(offer) == 0x1000);
        strcpy(formatted, (char*)memory + 0x1000);
        flatten(formatted);
        assert(
            !strstr(formatted, "Nanotech")
            && strstr(formatted, ultra ? "Ultra reward 100%%" : "Premium reward 100%%")
        );
        assert(strstr(formatted, ultra ? "30,000 bolts" : "4,000 bolts"));
        strcpy(
            (char*)memory + 0x100,
            ultra ? "You need 30,000 bolts to buy Ultra Nanotech"
                  : "You need 4,000 bolts to buy Premium Nanotech"
        );
        assert(npc_reward_message(warning) == 0x1000);
        strcpy(formatted, (char*)memory + 0x1000);
        flatten(formatted);
        assert(
            !strstr(formatted, "Nanotech")
            && strstr(formatted, ultra ? "Ultra reward" : "Premium reward")
        );
        assert(npc_reward_message(42) == 0x100); /* unrelated Orxon help */
    }
    enabled = 0;
    assert(npc_reward_message(0x271E) == 0x100);
    enabled = 1;
    level = 3;
    assert(npc_reward_message(0x271E) == 0x100); /* same id on another planet */
    /* Qwark's line after the PDA's sale (TEXT_BOUGHT_PDA, TEXT_GOT_PDA_AGAIN by disc) names
     * what the place gave; only on Oltanis, only those ids. */
    s_disc = &k_ntsc;
    assert(npc_reward_message(14003) == 0x100); /* another planet */
    level = LEVEL_OLTANIS;
    const int32_t given_ids[] = {14003, 21469};
    for (size_t i = 0; i < 2; ++i) {
        memory[0x1000] = 0;
        assert(npc_reward_message(given_ids[i]) == 0x1000);
        assert(strcmp((const char*)memory + 0x1000, "You got the Heli-Pack!") == 0);
    }
    assert(npc_reward_message(21474) == 0x100); /* PAL's id, on NTSC */
    s_disc = &k_pal;
    assert(npc_reward_message(21474) == 0x1000 && npc_reward_message(21469) == 0x100);
    given = 0;
    assert(npc_reward_message(14003) == 0x100); /* not shuffled: the game's line */
    given = 1;
    /* The other NPCs' and the pickups' lines, each on its own planet only. */
    s_disc = &k_ntsc;
    const struct {
        int level, id, cls;
    } lines[] = {{LEVEL_KERWAN, 3015, 909}, {LEVEL_KERWAN, 3016, 890}, {LEVEL_RILGAR, 5014, 925},
        {LEVEL_POKITARU, 11014, 298}, {LEVEL_HOVEN, 12006, 328}, {LEVEL_HOVEN, 12007, 282},
        {LEVEL_ARIDIA, 2015, 0}, {LEVEL_EUDORA, 4007, 0}, {LEVEL_EUDORA, 21471, 0},
        {LEVEL_BLARG, 6012, 0}, {LEVEL_GASPAR, 9002, 0}, {LEVEL_ORXON, 10011, 0},
        {LEVEL_QUARTU, 15011, 0}, {LEVEL_FLEET, 17002, 0}};
    for (size_t i = 0; i < sizeof lines / sizeof *lines; ++i) {
        char want[32];
        snprintf(want, sizeof want, "You got class %d!", lines[i].cls);
        level = lines[i].level;
        assert(npc_reward_message(lines[i].id) == 0x1000);
        assert(strcmp((const char*)memory + 0x1000, want) == 0);
        level = LEVEL_OLTANIS;
        assert(npc_reward_message(lines[i].id) == 0x100);
    }
    /* The Morph-o-Ray's pickup shares Oltanis with Qwark: each line names its own place. */
    assert(npc_given_source("ntsc", LEVEL_OLTANIS, 14002)->value == ITEM_MORPH_O_RAY);
    assert(npc_given_source("ntsc", LEVEL_OLTANIS, 21472)->value == ITEM_MORPH_O_RAY);
    assert(npc_given_source("pal", LEVEL_OLTANIS, 21477)->value == ITEM_MORPH_O_RAY);
    assert(!npc_given_source("pal", LEVEL_OLTANIS, 21472));
    assert(npc_given_source("pal", LEVEL_EUDORA, 21476)->value == ITEM_SUCK_CANNON);
    const npc_reward_source* codebot = npc_given_source("ntsc", LEVEL_FLEET, 17002);
    assert(codebot->kind == REWARD_SPECIAL && codebot->value == SPECIAL_CODEBOT);
    const npc_reward_source* raritanium = npc_given_source("ntsc", LEVEL_HOVEN, 12007);
    assert(raritanium->kind == REWARD_SPECIAL && raritanium->value == SPECIAL_RARITANIUM);
    level = 3;
    char prompt[120], huge[1000];
    assert(npc_nanotech_prompt(
        prompt, "Premium Nanotech for %d bolts", "Gold Bolt", SPECIAL_PREMIUM_NANOTECH
    ));
    assert(strcmp(prompt, "Gold Bolt for %d bolts") == 0);
    assert(npc_nanotech_prompt(
        prompt, "\x12 Buy NANOTECH\x01PREMIUM for 4,000 bolts", "Codebot", SPECIAL_PREMIUM_NANOTECH
    ));
    assert(strcmp(prompt, "\x12 Buy Codebot for 4,000 bolts") == 0);
    memset(huge, 'a', sizeof huge);
    huge[999] = 0;
    assert(npc_reward_prompt(prompt, "# Talk", huge));
    assert(strlen(prompt) < 120);
    assert(!npc_reward_prompt(prompt, huge, "Gold Bolt"));
    assert(npc_race_prompt(prompt, "\x12 Enter race", "Gold Bolt"));
    assert(strcmp(prompt, "\x12 Enter race - Reward: Gold Bolt") == 0);
    assert(!npc_race_prompt(prompt, "You need a Hoverboard to race", "Gold Bolt"));
    assert(npc_bouncer_prompt(prompt, "\x12 Bribe Bouncer with 4,000 bolts", "Devastator"));
    assert(strcmp(prompt, "\x12 Bribe Bouncer with 4,000 bolts to get Devastator") == 0);
    assert(!npc_bouncer_prompt(prompt, "You need 4,000 bolts to see Captain Qwark", "Devastator"));
    assert(npc_reward_prompt(prompt, "\x12 Buy \fHeli-Pack\x08 for 1,000 bolts", "Devastator"));
    assert(strcmp(prompt, "\x12 Buy \fDevastator\x08 for 1,000 bolts") == 0);
    assert(!strstr(prompt, "Heli-Pack") && !strstr(prompt, "Reward:"));
    assert(
        npc_reward_prompt(prompt, "\x12 Pay 2,000 Bolts for \fThruster-Pack\x08", "Bolt Grabber")
    );
    assert(strcmp(prompt, "\x12 Pay 2,000 Bolts for \fBolt Grabber\x08") == 0);
    assert(npc_reward_prompt(prompt, "\x12 Trade Raritanium for Persuader", "Devastator"));
    assert(strcmp(prompt, "\x12 Trade Raritanium for Devastator") == 0);
    assert(npc_reward_prompt(prompt, "You need 1,000 bolts for the Heli-Pack", "Devastator"));
    assert(strcmp(prompt, "You need 1,000 bolts for Devastator") == 0);
    assert(npc_race_native_flag("pal") == 0x13D490u);
    assert(npc_race_native_flag("ntsc") == 0x13D388u);
    assert(!npc_reward_source_for(3, 925)); /* class alone is not a location */
    for (size_t i = 0; i < sizeof npc_reward_sources / sizeof *npc_reward_sources; ++i) {
        const npc_reward_source* source = &npc_reward_sources[i];
        assert(npc_reward_source_for(source->level, source->cls) == source);
        if (!source->fixed) {
            assert(npc_reward_row(source) >= 0);
        }
    }
    assert(npc_reward_source_for(8, 1283)->value == ITEM_METAL_DETECTOR);
    assert(npc_reward_source_for(14, 851)->value == ITEM_PDA);
    printf("guest_text offset: %zu\n", offsetof(npc_text_api, guest_text));
    puts("NPC interaction text, format safety, source coverage and optional ABI passed");
    return 0;
}
