/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <string.h>
#include "galaxy_list.h"

enum { ARIDIA = 2, KERWAN = 3, RILGAR = 5, BLARG = 6, UMBRIS = 7, GASPAR = 9, ORXON = 10, HOVEN = 12,
       OLTANIS = 14, LEVELS = 19 };

int main(void) {
    uint8_t flags[LEVELS] = {0};
    uint8_t lacked[LEVELS];

    /* A player's save: Aridia unlocked while a swap showed Rilgar's flag left a 0 at 5 (the ship's
     * list ends there), and Rilgar then overwrote Aridia at 6. */
    const int unlocked[] = {ARIDIA, KERWAN, RILGAR, BLARG, UMBRIS, GASPAR, ORXON, HOVEN, OLTANIS};
    for (size_t i = 0; i < sizeof unlocked / sizeof unlocked[0]; ++i) flags[unlocked[i]] = 1;
    int32_t list[GALAXY_LIST_SIZE] = {KERWAN, UMBRIS, GASPAR, OLTANIS, BLARG, 0, RILGAR, HOVEN, ORXON};
    const int32_t mended[GALAXY_LIST_SIZE] = {KERWAN, UMBRIS, GASPAR, OLTANIS, BLARG, RILGAR, HOVEN, ORXON,
                                              ARIDIA};
    assert(galaxy_list_repair(flags, LEVELS, list, lacked));
    assert(memcmp(list, mended, sizeof list) == 0);
    for (int p = 0; p < LEVELS; ++p) assert(lacked[p] == (p == ARIDIA));

    /* A whole list is left as it is. */
    assert(!galaxy_list_repair(flags, LEVELS, list, lacked));
    assert(memcmp(list, mended, sizeof list) == 0);
    for (int p = 0; p < LEVELS; ++p) assert(!lacked[p]);

    /* Repeats, planets not unlocked and values out of range leave; nothing flagged, an empty list. */
    int32_t junk[GALAXY_LIST_SIZE] = {KERWAN, KERWAN, 4, -3, 99, ARIDIA};
    uint8_t two[LEVELS] = {0};
    two[KERWAN] = two[ARIDIA] = 1;
    assert(galaxy_list_repair(two, LEVELS, junk, 0));
    assert(junk[0] == KERWAN && junk[1] == ARIDIA && junk[2] == 0);
    uint8_t none[LEVELS] = {0};
    assert(galaxy_list_repair(none, LEVELS, junk, 0));
    for (int i = 0; i < GALAXY_LIST_SIZE; ++i) assert(junk[i] == 0);
    return 0;
}
