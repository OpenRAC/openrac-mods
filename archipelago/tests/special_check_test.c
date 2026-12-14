/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include "special_check.h"

int main(void) {
    /* sjorakh on logging in: the Persuader and the CodeBot owned (sent by the server), their
     * places never used, the room's settings not known yet. Neither place is had. */
    assert(!special_check_known(-1));
    assert(!special_check_had(-1, 0, 1));
    assert(!special_check_had(-1, 1, 1));

    /* A room that shuffles them: the save record alone says. */
    assert(special_check_known(1));
    assert(!special_check_had(1, 0, 1));
    assert(special_check_had(1, 1, 0));

    /* A room that does not: owning the item is having its place. */
    assert(special_check_known(0));
    assert(special_check_had(0, 0, 1));
    assert(!special_check_had(0, 1, 0));
    return 0;
}
