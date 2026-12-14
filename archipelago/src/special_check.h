/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SPECIAL_CHECK_H
#define SPECIAL_CHECK_H

/* Whether a special item's place (the Zoomerator, the Raritanium, the CodeBot, the Nanotech, the
 * Persuader) has been had. mode is the room's shuffle_items: 1, the mod's save record says (record);
 * 0, the game's ownership byte does (owned); below 0, not known yet (not connected, or the save
 * not yet judged): not had. Owning the item says nothing in a room that shuffles it: a player who
 * was sent the Persuader or the CodeBot would check their places on logging in. */
static inline int special_check_had(int mode, int record, int owned) {
    if (mode < 0) {
        return 0;
    }
    return mode == 1 ? record != 0 : owned != 0;
}

/* Whether a special place's check is known yet: until then the mod neither sends it nor counts it. */
static inline int special_check_known(int mode) {
    return mode >= 0;
}

#endif
