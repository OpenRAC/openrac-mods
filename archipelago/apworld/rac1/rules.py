# SPDX-License-Identifier: GPL-3.0-or-later
# The logic, Panda291's RAC1 world's (https://github.com/Panda291/Archipelago/tree/main/worlds/rac1).
# A planet opens with its coordinates (the shuffled item, or the NPC's event); a location needs all
# of its row's `hard` items, one of its `any` and one of its `any2`. A purchase of 7,500 bolts or
# more also needs the bolts, as vendor_logic says. A gold bolt holds progression only with
# gold_bolt_progression.
import dataclasses
from typing import TYPE_CHECKING, ClassVar

from BaseClasses import CollectionState
from rule_builder.rules import Has, HasAll, HasAny, Rule, True_
from typing_extensions import override
from worlds.generic.Rules import add_item_rule

from .data import GAME, PLANETS
from .defs import LocationData
from .items import GOLD_BOLT, ITEM_TABLE
from .locations import EVENT_ROWS, VICTORY, event_item
from .regions import SHIP

if TYPE_CHECKING:
    from . import RAC1World

# What each purchase costs, as Panda291's world prices it. A price below 7,500 is not in the logic.
PRICES: dict[str, int] = {
    "Eudora: the vendor's Glove of Doom": 7500,
    "Rilgar: the vendor's Mine Glove": 7500,
    "Rilgar: the shady salesman": 150000,
    "Batalia: the vendor's Devastator": 10000,
    "Gaspar: the vendor's Walloper": 7500,
    "Orxon: the vendor's Visibomb Gun": 15000,
    "Orxon: Ultra Nanotech": 30000,
    "Pokitaru: the vendor's Decoy Glove": 7500,
    "Hoven: the vendor's Drone Device": 7500,
    "Oltanis: the vendor's Tesla Claw": 40000,
    "Gold weapon case: Tesla Claw": 60000,
    "Gold weapon case: Bomb Glove": 20000,
    "Gold weapon case: Devastator": 60000,
    "Gold weapon case: Pyrocitor": 30000,
    "Gold weapon case: Mine Glove": 10000,
    "Gold weapon case: Blaster": 20000,
    "Gold weapon case: Morph-o-Ray": 20000,
    "Gold weapon case: Glove of Doom": 10000,
    "Gold weapon case: Decoy Glove": 10000,
    "Gold weapon case: Suck Cannon": 10000,
}

# A price, rounded down to one of these, needs this many bolts in all (Panda291's lookup).
BOLTS_NEEDED = {500: 500, 1000: 1500, 2000: 5500, 2500: 16000, 4000: 25000, 7500: 36500,
                10000: 75000, 15000: 130000, 20000: 150000, 30000: 220000, 40000: 290000,
                60000: 350000, 150000: 560000}

# The bolts a planet is counted for, once its coordinates are had. (Panda291's world adds these
# inside its loop over the bolt pack items, times the pack size; but its bolt packs are filler,
# which a state never holds, so here each planet counts once, and bolt packs not at all.)
PLANET_BOLTS = {"Novalis": 4800, "Kerwan": 2250, "Eudora": 4500, "Blarg": 2250, "Rilgar": 325,
                "Batalia": 3000, "Gaspar": 7850, "Orxon": 4750, "Pokitaru": 2430, "Hoven": 2600,
                "Oltanis": 4150}

JUMP = ("Heli-Pack", "Thruster-Pack")
LONG_RANGE = ("Visibomb Gun", "Devastator")
MEDIUM_RANGE = ("Visibomb Gun", "R.Y.N.O.", "Devastator", "Blaster")


def coordinates(planet: str) -> list[str]:
    # The items that open a planet: its shuffled coordinates and the NPC's, whichever exist.
    names = [f"{planet} Coordinates", f"{planet} Coordinates (NPC)"]
    events = {event_item(row) for row in EVENT_ROWS}
    return [name for name in names if name in ITEM_TABLE or name in events]


def planet(name: str) -> Rule:
    return HasAny(*coordinates(name))


def dig_spots() -> Rule:
    # The Metal Detector and a place to dig with it, any one of these (Panda291's can_farm_bolts).
    early = HasAny(*[name for p in ("Novalis", "Kerwan", "Aridia", "Eudora", "Batalia", "Pokitaru",
                                    "Hoven", "Quartu") for name in coordinates(p)])
    return Has("Metal Detector") & (
        early
        | (planet("Rilgar") & HasAny(*JUMP))
        | (planet("Blarg") & (Has("Swingshot") | HasAll("O2 Mask", "Trespasser")))
        | (planet("Umbris") & HasAll("Heli-Pack", "Swingshot"))
        | (planet("Gaspar") & HasAny(*JUMP, "Swingshot"))
        | (planet("Orxon") & Has("O2 Mask"))
        | (planet("Gemlik") & HasAll("Magneboots", "Swingshot", "Trespasser") & HasAny(*JUMP)
           & HasAny(*LONG_RANGE))
        | (planet("Oltanis") & HasAny("Magneboots", "Swingshot"))
        | (planet("Kalebo III") & HasAny(*MEDIUM_RANGE, "Bomb Glove") & HasAny(*JUMP, "Swingshot"))
        | (planet("Drek's Fleet") & (HasAll("O2 Mask", "Hydro-Pack") | Has("Hologuise")))
        | (planet("Veldin (return)") & HasAll("Magneboots", "Thruster-Pack", "Trespasser",
                                              "Hydrodisplacer", "Swingshot"))
    )


@dataclasses.dataclass()
class BoltTotal(Rule["RAC1World"], game=GAME):
    """The planets reachable add up to `needed` bolts."""
    needed: int

    @override
    def _instantiate(self, world: "RAC1World") -> Rule.Resolved:
        planets = tuple((tuple(coordinates(name)), bolts) for name, bolts in PLANET_BOLTS.items())
        return self.Resolved(needed=self.needed, planets=planets, player=world.player)

    class Resolved(Rule.Resolved):
        needed: int
        planets: tuple[tuple[tuple[str, ...], int], ...]
        skip_cache: ClassVar[bool] = True

        @override
        def _evaluate(self, state: CollectionState) -> bool:
            total = sum(bolts for names, bolts in self.planets if state.has_any(names, self.player))
            return total >= self.needed

        @override
        def item_dependencies(self) -> dict[str, set[int]]:
            return {name: set() for names, _ in self.planets for name in names}


def can_buy(world: "RAC1World", price: int) -> Rule:
    if price < 7500 or world.options.vendor_logic == world.options.vendor_logic.option_no_bolt_logic:
        return True_()
    if world.options.vendor_logic == world.options.vendor_logic.option_only_metal_detector:
        return dig_spots()
    step = max(step for step in BOLTS_NEEDED if step <= price)
    return dig_spots() | BoltTotal(BOLTS_NEEDED[step])


def is_progression(name: str) -> bool:
    return ITEM_TABLE[name].progression


def needs_filler(row: LocationData) -> bool:
    # A state holds only progression items, so a rule cannot ask for another: such a place is ruled
    # without it, and holds no progression.
    return any(not is_progression(name) for name in row.hard)


def row_rule(row: LocationData) -> Rule:
    hard = [name for name in row.hard if is_progression(name)]
    rule: Rule = HasAll(*hard) if hard else True_()
    for group in (row.any, row.any2):
        # One of a group that is not progression is left out: it only asks for more.
        names = [name for name in group if is_progression(name)]
        if names:
            rule = rule & HasAny(*names)
    for other in row.planets:
        rule = rule & planet(other)
    return rule


def holds_progression(row: LocationData, gold_progression: bool = False) -> bool:
    # A gold bolt holds progression only with gold_bolt_progression; a gold weapon case, which
    # takes all 40 gold bolts, never.
    if row.kind == "gold_vendor":
        return False
    return row.kind != "gold" or gold_progression


def gold_bolts_needed(world: "RAC1World") -> int:
    # The gold bolt items that make the 40 gold bolts a gold weapon case costs.
    return -(-40 // int(world.options.pack_size_gold_bolts.value))


def set_rules(world: "RAC1World") -> None:
    ship = world.get_region(SHIP)
    for index, name in enumerate(PLANETS):
        region = world.get_region(name)
        # Veldin, where the game starts, needs nothing.
        rule = True_() if index == 0 or name == world.starting_planet else planet(name)
        world.create_entrance(ship, region, rule, name=f"Fly to {name}", force_creation=True)

    for row in world.location_rows() + EVENT_ROWS:
        location = world.get_location(row.name)
        rule = row_rule(row)
        if row.name in PRICES:
            rule = rule & can_buy(world, PRICES[row.name])
        if row.kind == "gold_vendor":
            rule = rule & Has(GOLD_BOLT, gold_bolts_needed(world))
            if not world.options.start_in_new_game_plus:
                rule = rule & Has(VICTORY)
        world.set_rule(location, rule)
        if row.kind == "gold_vendor":
            add_item_rule(location, lambda item: not (item.player == world.player and item.name == GOLD_BOLT))
        if needs_filler(row) or not holds_progression(row, bool(world.options.gold_bolt_progression)):
            # An item rule, not EXCLUDED: EXCLUDED also keeps useful items out, and needs a filler
            # item for each such place, which a pool with the gold bolts off does not have.
            add_item_rule(location, lambda item, row=row: not item.advancement
                          or (world.options.shuffle_gold_weapons and row.kind == "gold"
                              and item.player == world.player and item.name == GOLD_BOLT))

    world.set_completion_rule(Has(VICTORY))
