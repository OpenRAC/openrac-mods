// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// NG++ 0.6.24's kill credit (src/kill_credit.h): the game names another weapon for the Clank
// Zapper's, the Walloper's and the Black Sheepinator's kills, so NG++ names them; every other
// weapon's kill keeps the game's credit.

#include <cstdint>

#include "check.h"
#include "kill_credit.h"

namespace {

using namespace ng_plus_plus;

constexpr std::uint32_t kEnemy = 0x01234500u;
constexpr std::uint32_t kWindow = 100;
constexpr int kLancer = 30;
constexpr int kZodiacItem = 43;

// Only the Clank Zapper and the Walloper are named from their hits; the Sheepinator's kills come
// from its sheep, without a hit.
void test_miscredited_items() {
    CHECK(miscredited(kClankZapperItem));
    CHECK(miscredited(kWalloperItem));
    CHECK(!miscredited(kSheepinatorItem));
    CHECK(!miscredited(kLancer));
    CHECK(!miscredited(kZodiacItem));
    CHECK(!miscredited(-1));
}

// A Zapper's or a Walloper's last hit names the kill, once.
void test_last_hit_names_kill() {
    KillCredit credit;
    credit.hit(kEnemy, kClankZapperItem, 10);
    CHECK(credit.take(kEnemy, 12, kWindow) == kClankZapperItem);
    CHECK(credit.take(kEnemy, 13, kWindow) == -1);

    credit.hit(kEnemy, kWalloperItem, 20);
    CHECK(credit.take(kEnemy, 20 + kWindow, kWindow) == kWalloperItem);
}

// Another weapon's later hit keeps that weapon's kill the game's to name.
void test_other_weapon_last() {
    KillCredit credit;
    credit.hit(kEnemy, kWalloperItem, 10);
    credit.hit(kEnemy, kLancer, 11);
    CHECK(credit.take(kEnemy, 12, kWindow) == -1);

    // And a hit of no known weapon too.
    credit.hit(kEnemy, kClankZapperItem, 30);
    credit.hit(kEnemy, -1, 31);
    CHECK(credit.take(kEnemy, 32, kWindow) == -1);

    // The Zapper hitting after the Lancer names it again.
    credit.hit(kEnemy, kLancer, 40);
    credit.hit(kEnemy, kClankZapperItem, 41);
    CHECK(credit.take(kEnemy, 42, kWindow) == kClankZapperItem);
}

// A hit too old names nothing (the game has forgotten its attacker too), another enemy's hit is not
// this one's, and pruning forgets the old hits.
void test_window_and_prune() {
    KillCredit credit;
    credit.hit(kEnemy, kClankZapperItem, 10);
    CHECK(credit.take(kEnemy, 10 + kWindow + 1, kWindow) == -1);

    credit.hit(kEnemy + 0x100, kWalloperItem, 10);
    CHECK(credit.take(kEnemy, 11, kWindow) == -1);

    credit.hit(kEnemy, kWalloperItem, 10);
    credit.hit(kEnemy + 0x200, kClankZapperItem, 500);
    credit.prune(500, kWindow);
    CHECK(credit.size() == 1u);
    CHECK(credit.take(kEnemy + 0x200, 501, kWindow) == kClankZapperItem);

    credit.hit(kEnemy, kWalloperItem, 10);
    credit.clear();
    CHECK(credit.size() == 0u);
}

// The sheep's spawn records the enemy it turns with (0, 3); a kill's own record is not that.
void test_sheep_turn_death() {
    CHECK(sheep_turn_death(0, 3));
    CHECK(!sheep_turn_death(0, 0));
    CHECK(!sheep_turn_death(0x100, 3));
    CHECK(!sheep_turn_death(0, -1));
}

}  // namespace

int main() {
    test_miscredited_items();
    test_last_hit_names_kill();
    test_other_weapon_last();
    test_window_and_prune();
    test_sheep_turn_death();
    return ng_plus_plus::test::result("ng_plus_plus_kill_credit");
}
