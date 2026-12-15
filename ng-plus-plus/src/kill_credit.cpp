// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The kills the game credits to the wrong weapon (kill_credit.h).

#include "kill_credit.h"

#include <iterator>

namespace ng_plus_plus {

bool miscredited(int item) {
    // The Sheepinator's kills are its sheep's, recorded without a hit: Combat::record_death.
    return item == kClankZapperItem || item == kWalloperItem;
}

void KillCredit::hit(std::uint32_t moby, int item, std::uint32_t tick) {
    // Another weapon's hit: its kill is the game's to name.
    if (!miscredited(item)) {
        m_hits.erase(moby);
        return;
    }

    m_hits[moby] = Hit{item, tick};
}

int KillCredit::take(std::uint32_t moby, std::uint32_t tick, std::uint32_t ticks) {
    const auto it = m_hits.find(moby);

    // No miscredited weapon's hit.
    if (it == m_hits.end()) {
        return -1;
    }

    const Hit hit = it->second;
    m_hits.erase(it);

    // Too old: the game itself has forgotten that attacker.
    return tick >= hit.tick && tick - hit.tick <= ticks ? hit.item : -1;
}

void KillCredit::prune(std::uint32_t tick, std::uint32_t ticks) {
    for (auto it = m_hits.begin(); it != m_hits.end();) {
        const bool old = tick < it->second.tick || tick - it->second.tick > ticks;
        it = old ? m_hits.erase(it) : std::next(it);
    }
}

}  // namespace ng_plus_plus
