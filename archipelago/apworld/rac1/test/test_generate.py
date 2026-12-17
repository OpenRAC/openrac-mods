# SPDX-License-Identifier: GPL-3.0-or-later
# Whole seeds, filled as Generate.py fills them, for option sets that once ran out of places.
from typing import ClassVar

from BaseClasses import CollectionState
from Fill import distribute_items_restrictive

from ..items import NANOTECH, PACKS
from ..locations import LOCATION_ROWS
from .bases import RAC1TestBase


class GenerateSeeds(RAC1TestBase):
    run_default_tests = False
    place_progression = True
    seeds: ClassVar[tuple[int, ...]] = (1, 2, 3)

    def test_seeds_fill_and_finish(self) -> None:
        for seed in self.seeds:
            with self.subTest(seed=seed):
                self.world_setup(seed)
                distribute_items_restrictive(self.multiworld)
                state = CollectionState(self.multiworld)
                state.sweep_for_advancements()
                self.assertTrue(self.multiworld.has_beaten_game(state, self.player))
                unreached = [location.name for location in self.multiworld.get_locations(self.player)
                             if not location.can_reach(state)]
                self.assertEqual(unreached, [])


class TestGenerateDefault(GenerateSeeds):
    options = {}


class TestGenerateGoldCasesFewPools(GenerateSeeds):
    # The ten cases hold no progression: their gold weapons were ten more progression items than
    # the few shuffled places could take.
    options = {"shuffle_gold_weapons": True, "start_in_new_game_plus": True,
               "shuffle_gadgets": False, "shuffle_packs": False, "shuffle_helmets": False,
               "shuffle_items": False, "shuffle_weapons": False, "shuffle_gold_bolts": False,
               "shuffle_infobots": False, "progressive_weapons": "progressive"}


class TestGenerateGoldCasesBeforeGoal(GenerateSeeds):
    options = {"shuffle_gold_weapons": True, "shuffle_skill_points": True,
               "progressive_weapons": "normal", "pack_size_gold_bolts": 8}


class TestGenerateProgressivePacksUnshuffled(GenerateSeeds):
    # The packs' own places keep their packs: as progressive packs reversed, the
    # Heli-Pack came last, behind places that need it.
    options = {"shuffle_packs": False, "progressive_packs": "progressive_reversed",
               "progressive_nanotech": "progressive_reversed", "shuffle_items": False}

    def test_unshuffled_places_hold_their_own_items(self) -> None:
        self.world_setup(1)
        for name in PACKS + NANOTECH:
            row = next(row for row in LOCATION_ROWS if row.vanilla == name)
            self.assertEqual(self.multiworld.get_location(row.name, self.player).item.name, name)


class TestGenerateEverything(GenerateSeeds):
    options = {"shuffle_items": True, "shuffle_skill_points": True, "shuffle_gold_weapons": True,
               "random_starting_planet": True, "starting_weapons": "random_item",
               "progressive_weapons": "progressive", "progressive_packs": "progressive_random",
               "progressive_nanotech": "progressive_random", "pack_size_gold_bolts": 4}
