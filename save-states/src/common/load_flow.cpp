// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// A load's steps (load_flow.h).
#include "load_flow.h"

namespace states {

LoadFlow::Step LoadFlow::next(const openrac_play_status& status) {
    // It took too long, or the port keeps saying no.
    if (++m_ticks > kMaxTicks || m_refused >= kMaxRefused) {
        return Step::GiveUp;
    }

    // The title: once, then the level loads.
    if (status.phase == OPENRAC_PLAY_FRONT_END) {
        // Asked already.
        if (m_moved) {
            return Step::Wait;
        }

        m_moved = true;
        return Step::Start;
    }

    const bool in_level = status.phase == OPENRAC_PLAY_PLAYING || status.phase == OPENRAC_PLAY_SCENE
                          || status.phase == OPENRAC_PLAY_MENU;

    // A level loads.
    if (!in_level) {
        return Step::Wait;
    }

    // Another level: once, then the game leaves it.
    if (status.level != m_level) {
        // Asked already.
        if (m_moved) {
            return Step::Wait;
        }

        m_moved = true;
        return Step::Travel;
    }

    // Just arrived: the level's first scene goes by before the player has control.
    if (m_moved && status.phase != OPENRAC_PLAY_PLAYING) {
        return m_ticks % kSkipEvery == 0 ? Step::Skip : Step::Wait;
    }

    return Step::Load;
}

}  // namespace states
