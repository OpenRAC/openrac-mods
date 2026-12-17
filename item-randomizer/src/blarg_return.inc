/* Blarg: Clank's part ends with the game putting Ratchet where Clank stood, at the
 * Hydrodisplacer's pickup (its script's Hero_ResetToPosition), past ground Ratchet reaches only with
 * the O2 Mask. Ratchet goes back to where he stood before Clank's part began instead: his last pose
 * in control on foot is kept, and when Clank's part ends in the same level load, he is placed there
 * once the player is in control again. */
static float s_blarg_ratchet[3];
static float s_blarg_ratchet_yaw;
static int s_blarg_ratchet_known;
static int s_blarg_was_clank;
static int s_blarg_return_pending;
static uint32_t s_blarg_load;

static void blarg_return_tick(int phase, uint32_t load) {
    if (load != s_blarg_load) {
        s_blarg_load = load;
        s_blarg_ratchet_known = s_blarg_was_clank = s_blarg_return_pending = 0;
    }
    if (current_level() != LEVEL_BLARG || !return_ship_active() || !s_api->hero_pose
        || !s_api->hero_place) {
        return;
    }
    const int clank = *byte_at(s_disc->hero_clank) != 0;

    // Clank's part just ended: Ratchet is to go back.
    if (s_blarg_was_clank && !clank && s_blarg_ratchet_known) {
        s_blarg_return_pending = 1;
    }
    s_blarg_was_clank = clank;
    if (clank || phase != OPENRAC_PLAY_PLAYING) {
        return;
    }

    openrac_pose pose = {0};
    pose.size = sizeof pose;
    if (s_api->hero_pose(&pose) != OPENRAC_HOOK_OK || pose.health <= 0) {
        return;
    }
    if (s_blarg_return_pending) {
        s_blarg_return_pending = 0;
        if (s_api->hero_place(s_mod, s_blarg_ratchet, s_blarg_ratchet_yaw,
                              OPENRAC_PLACE_INVULNERABLE | OPENRAC_PLACE_GROUND)
            == OPENRAC_HOOK_OK) {
            log_line(OPENRAC_LOG_INFO, "Blarg: Ratchet back where he was before Clank's part");
        }
        return;
    }
    memcpy(s_blarg_ratchet, pose.position, sizeof s_blarg_ratchet);
    s_blarg_ratchet_yaw = pose.rotation[2];
    s_blarg_ratchet_known = 1;
}
