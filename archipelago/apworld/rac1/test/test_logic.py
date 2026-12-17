# SPDX-License-Identifier: GPL-3.0-or-later
# The world's logic: the planets open with their coordinates, Drek needs his gadgets, and a pool
# turned off keeps its own items.
import unittest
from collections import Counter
from random import Random
from types import SimpleNamespace
from unittest.mock import Mock

from BaseClasses import CollectionState

from ..data import LOCATIONS, PLANETS
from ..items import ITEM_TABLE
from ..options import OPTION_PRESETS, RAC1Options
from ..rules import coordinates
from .bases import RAC1TestBase
from .. import RAC1World
from ..items import ITEM_NAME_GROUPS
from ..options import StartingWeapons
from ..gold_weapons import GOLD_WEAPONS, GOLD_ITEMS
from .. import STARTING_GADGETS


class TestStartingWeapons(unittest.TestCase):
    def test_gold_starts_with_and_without_case_shuffle(self) -> None:
        from ..gold_weapons import GOLD_LOCATION_ROWS
        base_rows = [row for row in LOCATIONS if row.id is not None]
        for enabled in (False, True):
            rows = base_rows + (GOLD_LOCATION_ROWS if enabled else [])
            expected = Counter(row.vanilla or "Gold Bolt" for row in rows)
            for gold, base in GOLD_WEAPONS.items():
                world = SimpleNamespace(starting_weapon=gold,
                                        options=SimpleNamespace(shuffle_gold_weapons=enabled))
                want = expected.copy()
                if not enabled:
                    want[base] -= 1
                    want[gold] += 1
                self.assertEqual(Counter(RAC1World.vanilla_item(world, row) for row in rows), +want)

    def test_single_starting_option(self) -> None:
        self.assertIn("starting_weapons", RAC1Options.type_hints)
        self.assertNotIn("keep_starting_gear", RAC1Options.type_hints)

    def test_random_candidates(self) -> None:
        for mode in ("vanilla", "shuffled", "non_broken", "unrestricted", "random_item"):
            world = SimpleNamespace(
                options=RAC1World.options_dataclass(**{
                    name: option.from_any(option.default) for name, option in RAC1Options.type_hints.items()
                    if name != "starting_weapons"} | {"starting_weapons": StartingWeapons.from_any(mode)}),
                random=Mock(wraps=Random(123)),
                progressive_weapons=lambda: False,
            )
            RAC1World.generate_early(world)
            if mode in ("vanilla", "shuffled"):
                self.assertEqual(world.starting_weapon, "Bomb Glove")
                world.random.choice.assert_not_called()
            else:
                candidates = world.random.choice.call_args_list[0].args[0]
                expected = ITEM_NAME_GROUPS["Weapons"] - ({"R.Y.N.O."} if mode == "non_broken" else set())
                if mode == "random_item":
                    # Panda291's random item: never the Drone Device, and a gadget too.
                    expected = expected - {"Drone Device"} | set(STARTING_GADGETS)
                self.assertEqual(set(candidates), expected)

    def test_every_weapon_swap_preserves_items(self) -> None:
        rows = [row for row in LOCATIONS if row.id is not None]
        expected = Counter(row.vanilla or "Gold Bolt" for row in rows)
        for weapon in ITEM_NAME_GROUPS["Weapons"] - set(GOLD_WEAPONS):
            world = SimpleNamespace(starting_weapon=weapon)
            self.assertEqual(Counter(RAC1World.vanilla_item(world, row) for row in rows), expected)


class TestRandomStartingWeapon(RAC1TestBase):
    options = {"starting_weapons": "non_broken"}

    def test_guaranteed_start(self) -> None:
        location = self.world.get_location("Veldin: the starting Bomb Glove")
        self.assertTrue(location.locked)
        self.assertEqual(location.item.name, self.world.starting_weapon)
        self.assertNotEqual(location.item.name, "R.Y.N.O.")
        self.assertTrue(location.can_reach(self.multiworld.state))


class TestUnrestrictedStartingWeapon(TestRandomStartingWeapon):
    options = {"starting_weapons": "unrestricted", "shuffle_weapons": False, "shuffle_vendor": False}

    def test_guaranteed_start(self) -> None:
        location = self.world.get_location("Veldin: the starting Bomb Glove")
        self.assertTrue(location.locked)
        self.assertIn(location.item.name, ITEM_NAME_GROUPS["Weapons"])
        self.assertTrue(location.can_reach(self.multiworld.state))


class TestDefault(RAC1TestBase):
    def test_new_game_plus_default(self) -> None:
        self.assertEqual(self.world.fill_slot_data()["start_in_new_game_plus"], 0)

    def test_vanilla_start(self) -> None:
        location = self.world.get_location("Veldin: the starting Bomb Glove")
        self.assertTrue(location.locked)
        self.assertEqual(location.item.name, "Bomb Glove")

    def test_story_planets_from_the_start(self) -> None:
        # Only the first flight is fixed; the two Novalis NPC rewards are now checks.
        self.sweep()
        self.assertTrue(self.can_reach_region("Novalis"))
        for planet in ("Aridia", "Kerwan", "Eudora"):
            self.assertFalse(self.can_reach_region(planet), planet)
        self.collect_by_name(["Aridia Coordinates", "Kerwan Coordinates"])
        self.assertTrue(self.can_reach_region("Aridia"))
        self.assertTrue(self.can_reach_region("Kerwan"))

    def test_planet_needs_its_coordinates(self) -> None:
        self.collect_by_name("Eudora Coordinates")
        self.sweep()
        self.assertTrue(self.can_reach_region("Eudora"))

    def test_drek_needs_the_magneboots(self) -> None:
        location = "Veldin (return): Drek"
        self.collect_by_name("Veldin (return) Coordinates")
        self.collect_by_name(["Heli-Pack", "O2 Mask", "Swingshot", "Trespasser", "Hydrodisplacer", "Thruster-Pack"])
        self.sweep()
        self.assertFalse(self.can_reach_location(location))
        self.collect_by_name("Magneboots")
        self.assertTrue(self.can_reach_location(location))


class TestNewGamePlus(RAC1TestBase):
    options = {"start_in_new_game_plus": True, "starting_weapons": "non_broken"}

    def test_mode_and_starting_weapon(self) -> None:
        self.assertEqual(self.world.fill_slot_data()["start_in_new_game_plus"], 1)
        location = self.world.get_location("Veldin: the starting Bomb Glove")
        self.assertEqual(location.item.name, self.world.starting_weapon)
        self.assertTrue(location.locked)


class TestGoldWeapons(RAC1TestBase):
    options = {"shuffle_gold_weapons": True, "start_in_new_game_plus": True}

    def test_ten_cases_and_weapons(self) -> None:
        cases = [row for row in self.world.location_rows() if row.kind == "gold_vendor"]
        self.assertEqual(len(cases), 10)
        self.assertEqual({row.vanilla for row in cases}, set(GOLD_WEAPONS))
        self.assertEqual(sum(item.name in GOLD_WEAPONS for item in self.multiworld.itempool), 10)
        self.assertEqual(self.world.fill_slot_data()["shuffle_gold_weapons"], 1)

    def test_currency_and_optional_case_rules(self) -> None:
        case = next(row for row in self.world.location_rows() if row.kind == "gold_vendor")
        spot = self.world.get_location(case.name)
        self.assertTrue(self.world.create_item("Gold Bolt").advancement)
        self.assertFalse(spot.item_rule(self.world.create_item("Gold Bolt")))
        self.assertFalse(spot.item_rule(self.world.create_item("Gold Devastator")))
        state = CollectionState(self.multiworld)
        state.add_item("Novalis Coordinates (NPC)", self.player)
        self.assertFalse(spot.can_reach(state))
        # The case's price: the Metal Detector and a place to dig (vendor_logic all_bolts).
        state.add_item("Metal Detector", self.player)
        state.add_item("Kerwan Coordinates", self.player)
        # A gold bolt item is a pack of 8 gold bolts (pack_size_gold_bolts): 5 make the 40.
        state.add_item("Gold Bolt", self.player, 4)
        self.assertFalse(spot.can_reach(state))
        state.add_item("Gold Bolt", self.player)
        self.assertTrue(spot.can_reach(state))

    def test_gold_weapons_satisfy_base_requirements(self) -> None:
        state = CollectionState(self.multiworld)
        item = self.world.create_item("Gold Devastator")
        state.collect(item, True)
        self.assertTrue(state.has("Devastator", self.player))
        state.remove(item)
        self.assertFalse(state.has("Devastator", self.player))


class TestGoldWeaponsCanBeFilled(TestGoldWeapons):
    place_progression = True

    def test_ten_cases_and_weapons(self) -> None:
        self.assertEqual(sum(row.kind == "gold_vendor" for row in self.world.location_rows()), 10)
        self.assertTrue(self.multiworld.can_beat_game(CollectionState(self.multiworld)))


class TestGoldWeaponsWithOtherPoolsOff(RAC1TestBase):
    place_progression = True
    options = {"shuffle_gold_weapons": True, "shuffle_gadgets": False, "shuffle_weapons": False,
               "shuffle_vendor": False, "shuffle_infobots": False, "shuffle_gold_bolts": False}

    def test_optional_case_fill(self) -> None:
        self.assertTrue(self.multiworld.can_beat_game(CollectionState(self.multiworld)))
        self.assertFalse(self.world.create_item("Gold Devastator").advancement)


class TestDrek(RAC1TestBase):
    def test_drek_needs_panda291s_items(self) -> None:
        self.collect_by_name(["Veldin (return) Coordinates", "Swingshot", "Magneboots"])
        self.collect_by_name(["Trespasser", "Hydrodisplacer"])  # no Heli-Pack, no O2 Mask
        self.sweep()
        self.assertFalse(self.can_reach_location("Veldin (return): Drek"))
        self.collect_by_name("Thruster-Pack")
        self.assertTrue(self.can_reach_location("Veldin (return): Drek"))


class TestPoolsOff(RAC1TestBase):
    options = {
        "shuffle_gadgets": False,
        "shuffle_weapons": False,
        "shuffle_vendor": False,
        "shuffle_gold_bolts": False,
        "shuffle_infobots": False,
    }

    def test_vanilla_items_stay(self) -> None:
        location = self.multiworld.get_location("Veldin: the starting Bomb Glove", self.player)
        self.assertEqual(location.item.name, "Bomb Glove")


class TestHardNeeds(RAC1TestBase):
    # The O2 Mask's jet fight needs the Pilot's Helmet, the Hologuise's challenge the Hoverboard.
    options = {"shuffle_items": True}

    def test_resort_owner_needs_pilots_helmet(self) -> None:
        self.collect_all_but(["Pilot's Helmet"])
        self.assertFalse(self.can_reach_location("Pokitaru: the resort owner"))
        self.collect_by_name("Pilot's Helmet")
        self.assertTrue(self.can_reach_location("Pokitaru: the resort owner"))

    def test_gadgetron_ceo_needs_hoverboard(self) -> None:
        self.collect_all_but(["Hoverboard"])
        self.assertFalse(self.can_reach_location("Kalebo III: the Gadgetron CEO's race"))
        self.collect_by_name("Hoverboard")
        self.assertTrue(self.can_reach_location("Kalebo III: the Gadgetron CEO's race"))


class TestOrxon(RAC1TestBase):
    def test_o2_mask_is_for_ratchets_part_only(self) -> None:
        # The mod plays Clank's part first, however the mask stands.
        self.collect_all_but(["O2 Mask"])
        self.assertTrue(self.can_reach_location("Orxon: Clank finds the Magneboots"))
        self.assertTrue(self.can_reach_location("Orxon: Clank's infobot"))
        self.assertFalse(self.can_reach_location("Orxon: Ratchet's infobot"))
        self.collect_by_name("O2 Mask")
        self.assertTrue(self.can_reach_location("Orxon: Ratchet's infobot"))


class TestBoltLogic(RAC1TestBase):
    def test_a_purchase_needs_bolts(self) -> None:
        # The Devastator (10,000 bolts): 75,000 bolts in all, more than the planets hold, so the
        # Metal Detector and a place to dig.
        location = "Batalia: the vendor's Devastator"
        self.collect_all_but(["Metal Detector"])
        self.assertFalse(self.can_reach_location(location))
        self.collect_by_name("Metal Detector")
        self.assertTrue(self.can_reach_location(location))

    def test_the_planets_bolts_buy_a_7500_purchase(self) -> None:
        location = "Gaspar: the vendor's Walloper"
        self.collect_by_name("Gaspar Coordinates")
        self.assertFalse(self.can_reach_location(location))
        self.collect_all_but(["Metal Detector"])
        self.assertTrue(self.can_reach_location(location))

    def test_the_premium_nanotech_is_not_priced(self) -> None:
        self.collect_by_name(["Orxon Coordinates", "Heli-Pack", "O2 Mask"])
        self.assertTrue(self.can_reach_location("Orxon: Premium Nanotech"))


class TestNoBoltLogic(RAC1TestBase):
    options = {"vendor_logic": "no_bolt_logic"}

    def test_a_purchase_needs_only_its_planet(self) -> None:
        self.collect_by_name("Batalia Coordinates")
        self.assertTrue(self.can_reach_location("Batalia: the vendor's Devastator"))


class TestOnlyMetalDetector(RAC1TestBase):
    options = {"vendor_logic": "only_metal_detector"}

    def test_the_planets_bolts_do_not_count(self) -> None:
        location = "Gaspar: the vendor's Walloper"
        self.collect_all_but(["Metal Detector"])
        self.assertFalse(self.can_reach_location(location))


class TestGoldBolts(RAC1TestBase):
    def test_gold_bolts_hold_progression(self) -> None:
        key = self.world.create_item("Swingshot")
        for row in LOCATIONS:
            if row.kind == "gold":
                self.assertTrue(self.multiworld.get_location(row.name, self.player).item_rule(key), row.name)

    def test_a_gold_bolt_needs_its_own_items(self) -> None:
        location = "Kalebo III: gold bolt 1"
        self.collect_by_name("Kalebo III Coordinates")
        self.sweep()
        self.assertFalse(self.can_reach_location(location))
        self.collect_by_name("Grindboots")
        self.assertTrue(self.can_reach_location(location))

    def test_the_taunter_is_progression(self) -> None:
        # Panda291's Veldin (return) gold bolt 1 needs the Taunter.
        self.assertTrue(self.world.create_item("Taunter").advancement)
        location = "Veldin (return): gold bolt 1"
        self.collect_all_but(["Taunter"])
        self.assertFalse(self.can_reach_location(location))
        self.collect_by_name("Taunter")
        self.assertTrue(self.can_reach_location(location))

    def test_codebot_needs_no_hologuise(self) -> None:
        row = next(row for row in LOCATIONS if row.name == "Drek's Fleet: the CodeBot")
        self.assertNotIn("Hologuise", row.hard)


class TestGoldBoltsWithoutProgression(RAC1TestBase):
    options = {"gold_bolt_progression": False}

    def test_gold_bolts_hold_no_progression(self) -> None:
        key = self.world.create_item("Swingshot")
        for row in LOCATIONS:
            if row.kind == "gold":
                self.assertFalse(self.multiworld.get_location(row.name, self.player).item_rule(key), row.name)


class TestFewPlacesForProgression(RAC1TestBase):
    options = {"shuffle_weapons": False, "shuffle_vendor": False, "shuffle_gold_bolts": False}
    place_progression = True

    def test_pre_fill_places_the_progression_and_the_game_can_be_beaten(self) -> None:
        self.assertFalse([item for item in self.multiworld.itempool if item.advancement])
        self.assertTrue(self.multiworld.can_beat_game(CollectionState(self.multiworld)))


class TestMultiworldKeepsProgressionShared(RAC1TestBase):
    def test_default_options_leave_it_to_the_main_fill(self) -> None:
        self.multiworld.players = 2
        self.assertFalse(self.world.places_own_progression())


class TestMultiworldShortOfPlaces(RAC1TestBase):
    # Gold bolts that may hold progression would give it room enough.
    options = {"shuffle_vendor": False, "gold_bolt_progression": False}
    # Short of places, the main fill can dead-end (seed 49127562165134269560): the base tests run
    # the world as it plays, placing its own progression.
    place_progression = True

    def test_it_places_its_own(self) -> None:
        self.multiworld.players = 2
        self.assertTrue(self.world.places_own_progression())


class TestStandardGoldBoltsOff(RAC1TestBase):
    # No filler in the pool: the expensive purchases still fill.
    options = {"shuffle_gold_bolts": False}


class TestStartingGearShuffled(RAC1TestBase):
    options = {"starting_weapons": "shuffled"}

    def test_bomb_glove_in_the_pool(self) -> None:
        self.assertIn("Bomb Glove", [item.name for item in self.multiworld.itempool])
        location = self.world.get_location("Veldin: the starting Bomb Glove")
        self.assertFalse(location.locked)
        self.assertIsNone(location.item)


class TestShuffledStartWithWeaponPoolOff(TestStartingGearShuffled):
    options = {"starting_weapons": "shuffled", "shuffle_weapons": False}


class TestSkillPointsOff(RAC1TestBase):
    def test_no_skill_points_by_default(self) -> None:
        names = [location.name for location in self.multiworld.get_locations(self.player)]
        self.assertFalse([name for name in names if "skill point" in name])


class TestSkillPointsOn(RAC1TestBase):
    options = {"shuffle_skill_points": True, "pack_size_gold_bolts": 1}

    def test_thirty_skill_points_and_as_many_items(self) -> None:
        rows = [row for row in LOCATIONS if row.kind == "skill"]
        self.assertEqual(len(rows), 30)
        names = [location.name for location in self.multiworld.get_locations(self.player)]
        for row in rows:
            self.assertIn(row.name, names)
        self.assertEqual(sum(item.name == "Gold Bolt" for item in self.multiworld.itempool), 40 + 30)

    def test_skill_points_may_hold_progression(self) -> None:
        coordinates_item = self.world.create_item("Veldin (return) Coordinates")
        for row in LOCATIONS:
            if row.kind == "skill":
                location = self.multiworld.get_location(row.name, self.player)
                self.assertTrue(location.item_rule(coordinates_item), row.name)

    def test_morph_o_ray_needed_only_for_its_skill_point(self) -> None:
        self.collect_all_but(["Morph-o-Ray"])
        self.assertFalse(self.can_reach_location("Rilgar: skill point 2"))
        self.assertTrue(self.can_reach_location("Rilgar: skill point 1"))
        self.collect_by_name("Morph-o-Ray")
        self.assertTrue(self.can_reach_location("Rilgar: skill point 2"))


class TestPresets(unittest.TestCase):
    def test_presets_name_options(self) -> None:
        for preset, values in OPTION_PRESETS.items():
            for option in values:
                self.assertIn(option, RAC1Options.type_hints, preset)


class TestData(unittest.TestCase):
    def test_rules_name_known_items(self) -> None:
        # Every item a rule asks for is in the pool, so a rule can never be impossible. Only gold
        # bolts ask for one that is not progression (the Bomb Glove, the Taunter), which the rule
        # leaves out; one of `any` stays progression.
        for row in LOCATIONS:
            for name in row.hard + row.any + row.any2:
                self.assertIn(name, ITEM_TABLE, row.name)
                if not ITEM_TABLE[name].progression:
                    self.assertEqual(row.kind, "gold", f"{row.name}: {name}")
            if row.any:
                self.assertTrue(any(ITEM_TABLE[name].progression for name in row.any), row.name)

    def test_every_planet_opens(self) -> None:
        for planet in PLANETS[1:]:
            self.assertTrue(coordinates(planet), planet)


class TestNPCInfobots(RAC1TestBase):
    def test_npc_checks_and_coordinate_items(self) -> None:
        from ..npc_infobots import NPC_LOCATION_ROWS
        self.assertEqual(len(NPC_LOCATION_ROWS), 13)
        self.assertEqual(len({row.id for row in NPC_LOCATION_ROWS}), 13)
        self.assertEqual(self.world.fill_slot_data()["npc_infobot_checks"], 1)
        for name in ("Novalis: the coordinates of Aridia",
                     "Batalia: the deserter, the coordinates of Gaspar",
                     "Batalia: the commando, the coordinates of Orxon"):
            location = self.world.get_location(name)
            self.assertIsNotNone(location.address)
            self.assertFalse(location.locked)
        self.sweep()
        self.assertFalse(self.can_reach_region("Gaspar"))
        self.collect_by_name("Gaspar Coordinates")
        self.assertTrue(self.can_reach_region("Gaspar"))


class TestNPCInfobotsOff(RAC1TestBase):
    options = {"shuffle_infobots": False}

    def test_off_keeps_npc_rewards_vanilla(self) -> None:
        from ..npc_infobots import NPC_LOCATION_ROWS
        for row in NPC_LOCATION_ROWS:
            spot = self.world.get_location(row.name)
            self.assertTrue(spot.locked)
            self.assertEqual(spot.item.name, row.vanilla)
        self.sweep()
        self.assertTrue(self.can_reach_region("Aridia"))
        self.assertTrue(self.can_reach_region("Kerwan"))


class TestUniqueRewards(unittest.TestCase):
    def test_one_source_per_coordinate(self) -> None:
        from ..locations import LOCATION_ROWS, EVENT_ROWS
        counts = Counter(row.vanilla for row in [*LOCATION_ROWS, *EVENT_ROWS]
                         if row.vanilla and row.vanilla.endswith(" Coordinates"))
        self.assertTrue(counts)
        self.assertEqual({name: count for name, count in counts.items() if count != 1}, {})


class TestEdwinaHydrodisplacer(RAC1TestBase):
    def test_kalebo_race_needs_no_magneboots(self) -> None:
        self.collect_by_name(["Kalebo III Coordinates", "Heli-Pack", "Swingshot", "Grindboots"])
        self.assertFalse(self.can_reach_location("Kalebo III: the Gadgetron CEO's race"))
        self.collect(self.world.create_item("Hoverboard"))
        self.assertTrue(self.can_reach_location("Kalebo III: the Gadgetron CEO's race"))

    def test_kalebo_help_desk_needs_no_heli_pack(self) -> None:
        self.collect_by_name(["Kalebo III Coordinates", "Swingshot", "Grindboots"])
        self.assertTrue(self.can_reach_location("Kalebo III: the help desk"))

    def test_fleet_needs_hologuise_only_where_its_rows_ask(self) -> None:
        # Flying to the Fleet takes its coordinates only; the infobot and gold bolt 2 ask for the
        # Hologuise, the CodeBot and gold bolt 1 do not.
        self.collect_all_but(["Hologuise"])
        self.assertTrue(self.can_reach_region("Drek's Fleet"))
        names = {location.name for location in self.multiworld.get_locations(self.player)}
        for name, needs in [("Drek's Fleet: the infobot", True), ("Drek's Fleet: the CodeBot", False),
                            ("Drek's Fleet: gold bolt 1", False), ("Drek's Fleet: gold bolt 2", True)]:
            if name in names:
                self.assertEqual(self.can_reach_location(name), not needs, name)
        self.collect_by_name("Hologuise")
        self.assertTrue(self.can_reach_location("Drek's Fleet: the infobot"))

    def test_fleet_infobot_needs_pilots_helmet_not_o2_mask(self) -> None:
        self.collect_by_name(["Drek's Fleet Coordinates", "Magneboots", "Swingshot", "Hologuise"])
        self.assertFalse(self.can_reach_location("Drek's Fleet: the infobot"))
        self.collect_by_name("Pilot's Helmet")
        self.assertTrue(self.can_reach_location("Drek's Fleet: the infobot"))

    def test_fleet_codebot_needs_water_equipment(self) -> None:
        self.collect_by_name(["Drek's Fleet Coordinates", "Hydro-Pack"])
        self.assertFalse(self.can_reach_location("Drek's Fleet: the CodeBot"))
        self.collect_by_name("O2 Mask")
        self.assertTrue(self.can_reach_location("Drek's Fleet: the CodeBot"))

    def test_drek_needs_no_o2_mask(self) -> None:
        self.collect_by_name(["Veldin (return) Coordinates", "Magneboots", "Swingshot",
                              "Trespasser", "Hydrodisplacer", "Thruster-Pack"])
        self.assertTrue(self.can_reach_location("Veldin (return): Drek"))
    def test_oltanis_pda_needs_only_magneboots(self) -> None:
        self.collect_by_name("Oltanis Coordinates")
        self.assertFalse(self.can_reach_location("Oltanis: the PDA's seller"))
        self.collect_by_name("Magneboots")
        self.assertTrue(self.can_reach_location("Oltanis: the PDA's seller"))
    def test_oltanis_morph_o_ray_requires_only_swingshot(self) -> None:
        self.collect_by_name("Oltanis Coordinates")
        self.assertFalse(self.can_reach_location("Oltanis: the Morph-o-Ray's pickup"))
        self.collect_by_name("Swingshot")
        self.assertTrue(self.can_reach_location("Oltanis: the Morph-o-Ray's pickup"))

    def test_oltanis_sam_requires_swingshot_and_grindboots(self) -> None:
        self.collect_by_name(["Oltanis Coordinates", "Swingshot"])
        self.assertFalse(self.can_reach_location("Oltanis: Sam, the coordinates of Quartu"))
        self.collect_by_name("Grindboots")
        self.assertTrue(self.can_reach_location("Oltanis: Sam, the coordinates of Quartu"))

    def test_quartu_bolt_grabber_requires_hydro_pack_and_o2_mask(self) -> None:
        self.collect_by_name("Quartu Coordinates")
        self.assertFalse(self.can_reach_location("Quartu: the Bolt Grabber's pickup"))
        self.collect_by_name("Hydro-Pack")
        self.assertFalse(self.can_reach_location("Quartu: the Bolt Grabber's pickup"))
        self.collect_by_name("O2 Mask")
        self.assertTrue(self.can_reach_location("Quartu: the Bolt Grabber's pickup"))

    def test_quartu_scientist_requires_only_swingshot(self) -> None:
        self.collect_by_name("Quartu Coordinates")
        self.assertFalse(self.can_reach_location("Quartu: the scientist, the coordinates of Kalebo III"))
        self.collect_by_name("Swingshot")
        self.assertTrue(self.can_reach_location("Quartu: the scientist, the coordinates of Kalebo III"))

    def test_quartu_disguise_route_requires_thruster(self) -> None:
        location = "Quartu: in disguise, the coordinates of Drek's Fleet"
        self.collect_by_name(["Quartu Coordinates", "Hologuise", "Heli-Pack", "Swingshot"])
        self.assertFalse(self.can_reach_location(location))
        self.collect_by_name("Thruster-Pack")
        self.assertTrue(self.can_reach_location(location))
    def test_hoven_gemlik_coordinates_need_a_jump_and_a_short_range_weapon(self) -> None:
        self.collect_by_name(["Hoven Coordinates", "Heli-Pack"])
        self.assertFalse(self.can_reach_location("Hoven: the coordinates of Gemlik"))
        self.collect_by_name("Blaster")
        self.assertTrue(self.can_reach_location("Hoven: the coordinates of Gemlik"))
    def test_hoven_raritanium_needs_no_hydro_pack(self) -> None:
        self.collect_by_name(["Hoven Coordinates", "Swingshot"])
        self.assertFalse(self.can_reach_location("Hoven: the Foreman's Raritanium"))
        self.collect_by_name("Thruster-Pack")
        self.assertTrue(self.can_reach_location("Hoven: the Foreman's Raritanium"))
    def test_gemlik_needs_trespasser_not_pilots_helmet(self) -> None:
        self.collect_by_name(["Gemlik Coordinates", "Heli-Pack", "Swingshot", "Magneboots", "Devastator"])
        self.assertFalse(self.can_reach_location("Gemlik: the coordinates of Oltanis"))
        self.collect_by_name("Trespasser")
        self.assertTrue(self.can_reach_location("Gemlik: the coordinates of Oltanis"))

    def test_pokitaru_bob_needs_only_the_planet(self) -> None:
        self.assertFalse(self.can_reach_location("Pokitaru: Bob"))
        self.collect_by_name("Pokitaru Coordinates")
        self.assertTrue(self.can_reach_location("Pokitaru: Bob"))

    def test_pokitaru_owner_needs_no_swingshot(self) -> None:
        self.collect_by_name(["Pokitaru Coordinates", "Heli-Pack", "Thruster-Pack"])
        self.assertFalse(self.can_reach_location("Pokitaru: the resort owner"))
        self.collect_by_name("Pilot's Helmet")
        self.assertTrue(self.can_reach_location("Pokitaru: the resort owner"))

    def test_pokitaru_persuader_needs_trespasser_and_hydrodisplacer_without_swingshot(self) -> None:
        self.collect_by_name("Pokitaru Coordinates")  # no Heli-Pack
        self.collect(self.world.create_item("Raritanium"))
        self.assertFalse(self.can_reach_location("Pokitaru: the Persuader"))
        self.collect_by_name("Trespasser")
        self.assertFalse(self.can_reach_location("Pokitaru: the Persuader"))
        self.collect_by_name("Hydrodisplacer")
        self.assertTrue(self.can_reach_location("Pokitaru: the Persuader"))

    def test_gaspar_helmet_needs_only_the_planet(self) -> None:
        self.assertFalse(self.can_reach_location("Gaspar: the Pilot's Helmet's pickup"))
        self.collect_by_name("Gaspar Coordinates")
        self.assertTrue(self.can_reach_location("Gaspar: the Pilot's Helmet's pickup"))

    def test_batalia_turret_requires_only_magneboots(self) -> None:
        self.collect_by_name("Batalia Coordinates")
        self.assertFalse(self.can_reach_location("Batalia: the turret's commando"))
        self.collect_by_name("Magneboots")
        self.assertTrue(self.can_reach_location("Batalia: the turret's commando"))
    def test_batalia_orxon_coordinates_need_only_the_planet(self) -> None:
        self.collect_by_name("Batalia Coordinates")
        self.assertTrue(self.can_reach_location("Batalia: the commando, the coordinates of Orxon"))
    def test_batalia_deserter_requires_only_grindboots(self) -> None:
        self.collect_by_name("Batalia Coordinates")
        self.assertFalse(self.can_reach_location("Batalia: the deserter, the coordinates of Gaspar"))
        self.collect_by_name("Grindboots")
        self.assertTrue(self.can_reach_location("Batalia: the deserter, the coordinates of Gaspar"))

    def test_blarg_shuttle_needs_no_movement_gadgets(self) -> None:
        # The NPC and the infobot it spawns are one check: the shuttle's.
        self.collect_by_name("Blarg Coordinates")
        self.assertTrue(self.can_reach_location("Blarg: the shuttle, the coordinates of Rilgar"))

    def test_blarg_hydrodisplacer_requires_only_trespasser(self) -> None:
        self.collect_by_name("Blarg Coordinates")
        self.assertFalse(self.can_reach_location("Blarg: the Hydrodisplacer's pickup"))
        self.collect_by_name("Trespasser")
        self.assertTrue(self.can_reach_location("Blarg: the Hydrodisplacer's pickup"))

    def test_rilgar_salesman_needs_a_jump_and_the_bolts(self) -> None:
        location = "Rilgar: the shady salesman"
        self.collect_by_name(["Rilgar Coordinates", "Metal Detector"])  # digs with a jump
        self.assertFalse(self.can_reach_location(location))
        self.collect_by_name("Thruster-Pack")
        self.assertTrue(self.can_reach_location(location))
    def test_rilgar_bouncer_does_not_require_hoverboard(self) -> None:
        self.collect_by_name(["Rilgar Coordinates", "Heli-Pack", "Swingshot", "Hydrodisplacer"])
        self.assertTrue(self.can_reach_location("Rilgar: the bouncer, the coordinates of Umbris"))

    def test_rilgar_bouncer_needs_the_hydrodisplacer(self) -> None:
        self.collect_by_name(["Rilgar Coordinates", "Heli-Pack", "Swingshot"])
        self.assertFalse(self.can_reach_location("Rilgar: the bouncer, the coordinates of Umbris"))
        self.collect_by_name("Hydrodisplacer")
        self.assertTrue(self.can_reach_location("Rilgar: the bouncer, the coordinates of Umbris"))
    def test_rilgar_race_does_not_require_swingshot(self) -> None:
        self.collect_by_name(["Rilgar Coordinates", "Heli-Pack"])
        self.assertFalse(self.can_reach_location("Rilgar: the Hoverboard race"))
        # Items-menu shuffle defaults off, so Hoverboard may be a locked reward.
        self.collect(self.world.create_item("Hoverboard"))
        self.assertTrue(self.can_reach_location("Rilgar: the Hoverboard race"))

    def test_eudora_warp_pad_requires_only_heli_pack(self) -> None:
        self.collect_by_name("Eudora Coordinates")
        self.assertFalse(self.can_reach_location("Eudora: Suck Cannon Pickup"))
        self.collect_by_name("Heli-Pack")
        self.assertTrue(self.can_reach_location("Eudora: Suck Cannon Pickup"))
    def test_helga_does_not_require_heli_pack(self) -> None:
        self.collect_by_name("Kerwan Coordinates")
        self.assertTrue(self.can_reach_location("Kerwan: Helga"))

    def test_aridia_gold_bolt_3_requires_magneboots(self) -> None:
        self.collect_all_but(["Magneboots"])
        self.assertFalse(self.can_reach_location("Aridia: gold bolt 3"))
        self.collect_by_name("Magneboots")
        self.assertTrue(self.can_reach_location("Aridia: gold bolt 3"))

    def test_novalis_gold_bolt_2_requires_hydro_pack(self) -> None:
        self.collect_all_but(["Hydro-Pack"])
        self.assertFalse(self.can_reach_location("Novalis: gold bolt 2"))
        self.collect_by_name("Hydro-Pack")
        self.assertTrue(self.can_reach_location("Novalis: gold bolt 2"))

    def test_hoven_gold_bolt_2_requires_hydrodisplacer(self) -> None:
        self.collect_all_but(["Hydrodisplacer"])
        self.assertFalse(self.can_reach_location("Hoven: gold bolt 2"))
        self.collect_by_name("Hydrodisplacer")
        self.assertTrue(self.can_reach_location("Hoven: gold bolt 2"))

    def test_hoven_gold_bolt_2_needs_only_hydrodisplacer(self) -> None:
        if "Hoven: gold bolt 2" not in {location.name for location in self.multiworld.get_locations(self.player)}:
            return
        self.collect_by_name(["Hoven Coordinates", "Hydrodisplacer"])
        self.assertTrue(self.can_reach_location("Hoven: gold bolt 2"))

    def test_fleet_gold_bolt_2_needs_pilots_helmet(self) -> None:
        if "Drek's Fleet: gold bolt 2" not in {location.name for location in self.multiworld.get_locations(self.player)}:
            return
        self.collect_by_name(["Drek's Fleet Coordinates", "Swingshot", "Magneboots", "Hologuise"])
        self.assertFalse(self.can_reach_location("Drek's Fleet: gold bolt 2"))
        self.collect_by_name("Pilot's Helmet")
        self.assertTrue(self.can_reach_location("Drek's Fleet: gold bolt 2"))

    def test_edwina_requires_hydrodisplacer(self) -> None:
        self.collect_by_name("Hoven Coordinates")  # no Heli-Pack
        self.assertFalse(self.can_reach_location("Hoven: Edwina"))
        self.collect_by_name("Hydrodisplacer")
        self.assertTrue(self.can_reach_location("Hoven: Edwina"))



class TestProgressivePacks(RAC1TestBase):
    options = {"progressive_packs": "progressive_reversed"}

    def test_three_progressive_packs_give_the_packs_in_order(self) -> None:
        names = [item.name for item in self.multiworld.itempool] + [
            location.item.name for location in self.multiworld.get_filled_locations(self.player)]
        self.assertEqual(names.count("Progressive Pack"), 3)
        self.assertFalse({"Heli-Pack", "Thruster-Pack", "Hydro-Pack"} & set(names))
        self.assertEqual(self.world.fill_slot_data()["pack_order"],
                         [ITEM_TABLE[name].id for name in ("Hydro-Pack", "Thruster-Pack", "Heli-Pack")])
        state = CollectionState(self.multiworld)
        item = self.world.create_item("Progressive Pack")
        state.collect(item, True)
        self.assertTrue(state.has("Hydro-Pack", self.player))
        self.assertFalse(state.has("Thruster-Pack", self.player))
        state.collect(self.world.create_item("Progressive Pack"), True)
        self.assertTrue(state.has("Thruster-Pack", self.player))
        state.remove(item)
        self.assertFalse(state.has("Thruster-Pack", self.player))
        self.assertTrue(state.has("Hydro-Pack", self.player))


class TestProgressiveWeapons(RAC1TestBase):
    options = {"progressive_weapons": "progressive", "shuffle_gold_weapons": True,
               "start_in_new_game_plus": True}

    def test_a_weapon_and_its_gold_version_are_two_copies(self) -> None:
        names = [item.name for item in self.multiworld.itempool] + [
            location.item.name for location in self.multiworld.get_filled_locations(self.player)]
        self.assertEqual(names.count("Progressive Blaster"), 2)
        self.assertNotIn("Gold Blaster", names)
        state = CollectionState(self.multiworld)
        state.collect(self.world.create_item("Progressive Blaster"), True)
        self.assertTrue(state.has("Blaster", self.player))


class TestProgressiveNanotech(RAC1TestBase):
    options = {"progressive_nanotech": "progressive", "shuffle_items": True}

    def test_two_progressive_nanotech(self) -> None:
        self.assertEqual(sum(item.name == "Progressive Nanotech" for item in self.multiworld.itempool), 2)


class TestSplitPools(RAC1TestBase):
    options = {"shuffle_packs": False, "shuffle_helmets": False}

    def test_packs_and_helmets_stay(self) -> None:
        for row in self.world.location_rows():
            if row.vanilla in ("Heli-Pack", "Thruster-Pack", "Hydro-Pack", "Sonic Summoner",
                               "Pilot's Helmet", "O2 Mask"):
                location = self.world.get_location(row.name)
                self.assertTrue(location.locked, row.name)
                self.assertEqual(location.item.name, row.vanilla)
            if row.vanilla in ("Swingshot", "Magneboots"):
                self.assertFalse(self.world.get_location(row.name).locked, row.name)


class TestGoldBoltPacks(RAC1TestBase):
    options = {"pack_size_gold_bolts": 10}

    def test_fewer_gold_bolt_items_and_bolt_packs_for_the_rest(self) -> None:
        names = [item.name for item in self.multiworld.itempool]
        self.assertEqual(names.count("Gold Bolt"), 1 + 6)
        self.assertGreater(names.count("Bolt Pack"), 0)
        self.assertEqual(self.world.fill_slot_data()["pack_size_gold_bolts"], 10)


class TestGoldBoltPacksOffWithoutShuffle(RAC1TestBase):
    options = {"pack_size_gold_bolts": 10, "shuffle_gold_bolts": False}

    def test_forced_to_one(self) -> None:
        self.assertEqual(self.world.fill_slot_data()["pack_size_gold_bolts"], 1)


class TestRandomStartingItem(RAC1TestBase):
    options = {"starting_weapons": "random_item"}

    def test_guaranteed_start(self) -> None:
        location = self.world.get_location("Veldin: the starting Bomb Glove")
        self.assertTrue(location.locked)
        self.assertNotEqual(location.item.name, "Drone Device")
        self.assertTrue(location.can_reach(self.multiworld.state))
