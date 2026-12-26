// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// What a load does at each tick: a state goes back only in its own level, so from another level or
// the title the game goes there first, and the state is loaded once the player has control.
#pragma once

#include "openrac/openrac_mod.h"

namespace states {

class LoadFlow {
public:
    // What to do at this tick.
    enum class Step {
        Wait,    // Nothing.
        Load,    // Try the state; refused() when the port says no.
        Start,   // From the title: a new game in the level; not_moved() when refused.
        Travel,  // From another level: travel to it; not_moved() when refused.
        Skip,    // A scene plays on the way: skip it.
        GiveUp,  // It will not work.
    };

    // How long the port may refuse the state (3 seconds of ticks), and the whole load may take.
    static constexpr int kMaxRefused = 180;
    static constexpr int kMaxTicks = 60 * 90;
    // The ticks between two tries to skip a scene.
    static constexpr int kSkipEvery = 30;

    // Starts a load of a state of `level`.
    explicit LoadFlow(int level) : m_level(level) {}

    // Returns the step for this tick.
    Step next(const openrac_play_status& status);

    // The port refused the state at this tick.
    void refused() { ++m_refused; }

    // The port refused to start or to travel: asked again at the next tick.
    void not_moved() { m_moved = false; }

    // Returns the level the state is of.
    int level() const { return m_level; }

    // Returns whether the game had to go to the level.
    bool moved() const { return m_moved; }

private:
    int m_level;
    int m_ticks = 0;
    int m_refused = 0;
    bool m_moved = false;
};

}  // namespace states
