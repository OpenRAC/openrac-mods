/* Blarg: after Clank's part, Ratchet is put back where he was before it (blarg_return.inc). */
#include <assert.h>
#include <string.h>
#include "openrac/openrac_mod.h"
#include "rando.h"
static int active = 1, level = LEVEL_BLARG, places;
static uint32_t loads = 1;
static uint8_t clank;
static float position[3], placed[3], placed_yaw, yaw;
static const struct { unsigned hero_clank; } disc = {0}, *s_disc = &disc;
static openrac_mod* s_mod;
static int current_level(void) { return level; }
static int return_ship_active(void) { return active; }
static uint8_t* byte_at(unsigned p) { (void)p; return &clank; }
static void log_line(int severity, const char* text) { (void)severity; (void)text; }
static int hero_pose(openrac_pose* p) {
    p->health = 4;
    memcpy(p->position, position, sizeof position);
    p->rotation[2] = yaw;
    return OPENRAC_HOOK_OK;
}
static int hero_place(openrac_mod* m, const float p[3], float y, uint32_t flags) {
    (void)m; (void)flags;
    memcpy(placed, p, sizeof placed);
    placed_yaw = y;
    ++places;
    return OPENRAC_HOOK_OK;
}
static const openrac_api api = {.hero_pose = hero_pose, .hero_place = hero_place}, *s_api = &api;
#include "blarg_return.inc"

static void at(float x, float y, float z) { position[0] = x; position[1] = y; position[2] = z; }

int main(void) {
    // Ratchet in control, then Clank's part, then back: Ratchet where he last stood, once.
    at(1, 2, 3); yaw = 0.5f;
    blarg_return_tick(OPENRAC_PLAY_PLAYING, loads);
    clank = 1; at(7, 8, 9);
    blarg_return_tick(OPENRAC_PLAY_PLAYING, loads);
    clank = 0;
    blarg_return_tick(OPENRAC_PLAY_SCENE, loads);  // the switch back is a scene: wait for control
    assert(places == 0);
    blarg_return_tick(OPENRAC_PLAY_PLAYING, loads);
    assert(places == 1 && placed[0] == 1 && placed[1] == 2 && placed[2] == 3 && placed_yaw == 0.5f);
    blarg_return_tick(OPENRAC_PLAY_PLAYING, loads);
    assert(places == 1);

    // Clank's part ended by a new level load (a death, a reload): the game's place stands.
    clank = 1;
    blarg_return_tick(OPENRAC_PLAY_PLAYING, loads);
    clank = 0;
    blarg_return_tick(OPENRAC_PLAY_PLAYING, ++loads);
    assert(places == 1);

    // Another level, or the randomizer off: nothing.
    level = LEVEL_ORXON; clank = 1;
    blarg_return_tick(OPENRAC_PLAY_PLAYING, loads);
    clank = 0;
    blarg_return_tick(OPENRAC_PLAY_PLAYING, loads);
    assert(places == 1);
    level = LEVEL_BLARG; active = 0; clank = 1;
    blarg_return_tick(OPENRAC_PLAY_PLAYING, loads);
    clank = 0;
    blarg_return_tick(OPENRAC_PLAY_PLAYING, loads);
    assert(places == 1);
    return 0;
}
