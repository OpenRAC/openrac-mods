// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// 0.6.24: the kills the game credits to the wrong weapon. A kill's experience goes to the weapon
// named by the last-weapon byte (+0x17) of the dead enemy's health record (SetDeathBits). The game
// sets that byte from the hit's source (moby_get_kind_slot, func_002AD980): the weapon in hand for
// its own moby or a moby it owns, else the first item whose current version's row (+0x14) has the
// source's class or its owner's (+0xB8), else 255 (no experience). Three weapons lose their kills
// at the versions NG++ levels on, which the game never needed experience for:
//
// - The Clank Zapper: its beam (class 3800, owned by Ratchet, not by the weapon in hand) is the
//   class of its first version's row only. At its last version, the Clank Shocker (row class 601),
//   nothing matches the beam, and Ratchet's own class (0) matches another item's row: the kill goes
//   to that item.
// - The Walloper: its punches earn it no experience in play (T-176), as its last version's row
//   names no class of the punch's source; the hit NG++ sees is the weapon in hand's (fired_item).
// - The Sheepinator at its last version, the Black Sheepinator: the dark sheep's spawn
//   (dark_sheep_spawn_from_object, func_L00_00408800; PAL's func_L00_0040D328) records the death
//   without naming the Sheepinator, as the white sheep's spawn does (its byte 0x10), so the kill
//   goes to whichever weapon hit the enemy last.
//
// Each such kill is named here before the game's award runs: the award then gives the experience,
// once, in the same amount as for any weapon, and the level-up and tier logic see an ordinary gain.
// Without NG++ the game's own credit is untouched.

#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace ng_plus_plus {

// The items whose kills the game names wrongly.
inline constexpr int kClankZapperItem = 9;
inline constexpr int kSheepinatorItem = 16;
inline constexpr int kWalloperItem = 53;

// The dark sheep the Black Sheepinator makes (MOBY_CLASS_DARK_SHEEP).
inline constexpr int kDarkSheepClass = 3760;

// How long, in sixtieths of a second, the last hit of a miscredited weapon names the enemy's death:
// about the game's own (its health record forgets the attacker 0x79 of its ticks after the last hit).
inline constexpr int kKillCreditSixtieths = 120;

// Returns whether the game names a kill of item `item`'s hit wrongly, so NG++ names it.
bool miscredited(int item);

// Returns whether a recorded death with `flags` and `arg` is the way a sheep's spawn records the
// enemy it turned (SetDeathBits(self, 0, 3)). Other deaths are recorded that way too: the caller
// also checks for the dark sheep at the enemy's place.
inline bool sheep_turn_death(std::int32_t flags, std::int32_t arg) {
    return flags == 0 && arg == 3;
}

// The last hit each enemy took, when it was a miscredited weapon's. Only the game's thread uses it.
class KillCredit {
public:
    // A hit of item `item` (-1 none known) on the moby at `moby` at tick `tick`. A miscredited
    // weapon's hit names the moby's death; any other weapon's forgets that, so its own kill keeps
    // the game's credit.
    void hit(std::uint32_t moby, int item, std::uint32_t tick);

    // Returns the item the death of `moby` at `tick` is credited to, -1 for the game's own, and
    // forgets the moby. A hit more than `ticks` before is too old.
    int take(std::uint32_t moby, std::uint32_t tick, std::uint32_t ticks);

    // Forgets the hits more than `ticks` before `tick`.
    void prune(std::uint32_t tick, std::uint32_t ticks);

    // Forgets every hit (another level).
    void clear() { m_hits.clear(); }

    // Returns how many hits stand.
    std::size_t size() const { return m_hits.size(); }

private:
    struct Hit {
        int item = -1;
        std::uint32_t tick = 0;
    };

    std::unordered_map<std::uint32_t, Hit> m_hits;  // Moby address to its last miscredited hit.
};

}  // namespace ng_plus_plus
