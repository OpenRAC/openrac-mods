# SPDX-License-Identifier: GPL-3.0-or-later
# Ratchet & Clank (OpenRAC) for Archipelago.
#
# The locations, items and logic are the item randomizer's table (item-randomizer/src/logic.c),
# in data.py, which archipelago/tools/dump_table.c writes: the mod and the world use the same ids.
# Each planet is a region, opened by its coordinates (an item, from an infobot, or an event, from
# an NPC the game always has). The goal is beating Drek.
from typing import Any, Mapping

from BaseClasses import CollectionState, Item, ItemClassification, Tutorial
from Fill import fill_restrictive
from worlds.AutoWorld import WebWorld, World

from .data import GAME, PLANETS
from .defs import LocationData
from .gold_weapons import GOLD_WEAPONS
from .items import (BOLT_PACK, FILLER, GOLD_BOLT, ITEM_NAME_GROUPS, ITEM_NAME_TO_ID, ITEM_TABLE, NANOTECH, PACKS,
                    PROGRESSIVE_NANOTECH, PROGRESSIVE_PACK, PROGRESSIVE_WEAPONS, RAC1Item, classification)
from .locations import EVENT_ROWS, LOCATION_NAME_GROUPS, LOCATION_NAME_TO_ID, LOCATION_ROWS, event_item
from .options import OPTION_GROUPS, OPTION_PRESETS, RAC1Options
from .regions import SHIP, create_regions
from .rules import holds_progression, set_rules

# The gadgets a random starting item may be (Panda291's GADGETS).
STARTING_GADGETS = ("Swingshot", "Trespasser", "Hydrodisplacer", "Metal Detector", "PDA", "Hologuise")

# Which option shuffles a gadget pool row, by what the game gives there.
GADGET_POOLS = {**{name: "shuffle_packs" for name in PACKS},
                **{name: "shuffle_helmets" for name in ("Sonic Summoner", "Pilot's Helmet", "O2 Mask")},
                **{name: "shuffle_boots" for name in ("Magneboots", "Grindboots")}}
from .starting_planet import starting_candidates


# In a multiworld, a world with fewer spare places for its progression than this places it itself.
# Every option set has at most 7 or at least 10: two players of 7 failed 1 seed in 1000, of 10 none.
ROOM_FOR_KEYS = 8
KEY_FILL_ATTEMPTS = 100


class RAC1Web(WebWorld):
    theme = "partyTime"
    rich_text_options_doc = True
    bug_report_page = "https://github.com/OpenRAC/openrac-mods/issues"
    option_groups = OPTION_GROUPS
    options_presets = OPTION_PRESETS
    tutorials = [
        Tutorial(
            "Multiworld Setup Guide",
            "How to play Ratchet & Clank in a multiworld with OpenRAC.",
            "English",
            "setup_en.md",
            "setup/en",
            ["Lynder063"],
        )
    ]


class RAC1World(World):
    """Ratchet & Clank (2002), played natively on PC through OpenRAC. A lombax and a robot cross
    the Solana galaxy to stop Chairman Drek: every gadget, weapon, vendor slot, gold bolt and
    infobot may hold another world's item."""

    game = GAME
    web = RAC1Web()
    options_dataclass = RAC1Options
    options: RAC1Options
    origin_region_name = SHIP

    item_name_to_id = ITEM_NAME_TO_ID
    location_name_to_id = LOCATION_NAME_TO_ID
    item_name_groups = ITEM_NAME_GROUPS
    location_name_groups = LOCATION_NAME_GROUPS

    def generate_early(self) -> None:
        if not self.options.shuffle_gold_bolts:
            self.options.pack_size_gold_bolts.value = 1
        self.starting_weapon = "Bomb Glove"
        if self.options.starting_weapons in ("non_broken", "unrestricted", "random_item"):
            weapons = sorted(ITEM_NAME_GROUPS["Weapons"])
            if self.options.starting_weapons == "non_broken":
                weapons.remove("R.Y.N.O.")
            if self.options.starting_weapons == "random_item":
                weapons.remove("Drone Device")
                if self.options.shuffle_gadgets:
                    weapons += STARTING_GADGETS
            self.starting_weapon = self.random.choice(weapons)

        # The orders the progressive packs and nanotech give their items in.
        self.pack_order = list(PACKS)
        self.nanotech_order = list(NANOTECH)
        for order, option in ((self.pack_order, self.options.progressive_packs),
                              (self.nanotech_order, self.options.progressive_nanotech)):
            if option == "progressive_reversed":
                order.reverse()
            elif option == "progressive_random":
                self.random.shuffle(order)
        self.progressive: dict[str, tuple[str, ...]] = {}
        if self.options.progressive_packs:
            self.progressive[PROGRESSIVE_PACK] = tuple(self.pack_order)
        if self.options.progressive_nanotech:
            self.progressive[PROGRESSIVE_NANOTECH] = tuple(self.nanotech_order)
        if self.progressive_weapons():
            self.progressive.update(PROGRESSIVE_WEAPONS)

        self.starting_planet = "Veldin"
        self.starting_vendor = None
        self.starting_vendor_item = None
        if getattr(self.options, "random_starting_planet", False):
            candidates = starting_candidates(self)
            self.starting_planet, self.starting_vendor, keys = self.random.choice(candidates)
            if keys:
                self.starting_vendor_item = self.random.choice(keys)

    def vanilla_item(self, row: LocationData) -> str:
        if row.kind == "start":
            return self.starting_weapon
        if (getattr(getattr(self, "options", None), "random_starting_planet", False) and self.starting_planet != "Novalis"
                and row.vanilla == f"{self.starting_planet} Coordinates"):
            return "Novalis Coordinates"
        swapped = self.starting_weapon
        if swapped in GOLD_WEAPONS and not self.options.shuffle_gold_weapons:
            swapped = GOLD_WEAPONS[swapped]
        if row.vanilla == swapped:
            return "Bomb Glove"
        return row.vanilla or GOLD_BOLT

    def progressive_weapons(self) -> bool:
        # A weapon and its gold version are one progressive item only with the gold cases shuffled:
        # else the cases are not locations, and nothing could hold the second.
        return (self.options.progressive_weapons == "progressive"
                and bool(self.options.shuffle_gold_weapons))

    def item_name(self, name: str) -> str:
        # The item that stands for `name` in this slot: its progressive item, when it has one.
        for progressive, order in self.progressive.items():
            if name in order:
                return progressive
        return name

    def location_rows(self) -> list[LocationData]:
        # The rows that are locations in this slot: the skill points only with their option.
        return [row for row in LOCATION_ROWS
                if (row.kind != "skill" or self.options.shuffle_skill_points)
                and (row.kind != "gold_vendor" or self.options.shuffle_gold_weapons)]

    def shuffled(self, row: LocationData) -> bool:
        # The starting location has its own mode, independent of the weapon pool.
        if row.kind == "start":
            return self.options.starting_weapons == "shuffled"
        pool = GADGET_POOLS.get(row.vanilla, row.pool) if row.pool == "shuffle_gadgets" else row.pool
        return bool(getattr(self.options, pool).value)

    def create_item(self, name: str) -> RAC1Item:
        item = ITEM_TABLE[name]
        kind = (ItemClassification.progression_skip_balancing
                if name == GOLD_BOLT and self.options.shuffle_gold_weapons else classification(item))
        if name in GOLD_WEAPONS and self.options.progressive_weapons == "vanilla":
            # A gold weapon does nothing until its weapon is had: it opens no way.
            kind = ItemClassification.useful
        elif name in GOLD_WEAPONS:
            base = GOLD_WEAPONS[name]
            source = next(row for row in LOCATION_ROWS if row.vanilla == base)
            if not self.shuffled(source) and self.vanilla_item(source) == base:
                # Its fixed base weapon already supplies every logic requirement.
                kind = ItemClassification.useful
        return RAC1Item(name, kind, item.id, self.player)

    def collect_item(self, state: CollectionState, item: Item, remove: bool = False) -> str | None:
        if item.advancement and item.name in GOLD_WEAPONS and self.options.progressive_weapons != "vanilla":
            return GOLD_WEAPONS[item.name]
        return super().collect_item(state, item, remove)

    def collect(self, state: CollectionState, item: Item) -> bool:
        # A progressive item also counts as the next item of its order.
        change = super().collect(state, item)
        order = self.progressive.get(item.name)
        if change and order:
            count = state.prog_items[self.player][item.name]
            if count <= len(order):
                state.prog_items[self.player][order[count - 1]] += 1
        return change

    def remove(self, state: CollectionState, item: Item) -> bool:
        order = self.progressive.get(item.name)
        count = state.prog_items[self.player][item.name]
        change = super().remove(state, item)
        if change and order and 0 < count <= len(order):
            state.prog_items[self.player][order[count - 1]] -= 1
            if state.prog_items[self.player][order[count - 1]] < 1:
                del state.prog_items[self.player][order[count - 1]]
        return change

    def get_filler_item_name(self) -> str:
        return FILLER

    def create_regions(self) -> None:
        create_regions(self)
        for row in EVENT_ROWS:
            location = self.get_location(row.name)
            name = event_item(row)
            if self.options.random_starting_planet and row.planet == "Veldin":
                name = f"{self.starting_planet} Coordinates"
            location.place_locked_item(RAC1Item(name, ItemClassification.progression, None, self.player))

    def create_items(self) -> None:
        # A pool turned off keeps the game's own item in place; the rest go to the multiworld.
        self.own_progression = []
        own = self.places_own_progression()
        if self.options.shuffle_infobots and not own:
            # NPC coordinates no longer open both first planets for free. Keep one initial
            # flight in the first reachable sphere, also when another world shares our pool.
            exit_item = ("Novalis Coordinates" if self.options.random_starting_planet
                         and self.starting_planet != "Novalis" else
                         self.random.choice(("Aridia Coordinates", "Kerwan Coordinates")))
            early = self.multiworld.local_early_items[self.player]
            early[exit_item] = max(early.get(exit_item, 0), 1)

        # With gold bolt packs, only enough gold bolt items for the cases and some more: the rest of
        # their places hold bolt packs (Panda291's count: 1 + 60 gold bolts' worth).
        pack = int(self.options.pack_size_gold_bolts.value)
        gold_left = 1 + -(-60 // pack) if pack > 1 else None

        for row in self.location_rows():
            # A place left as the game has it gives its own item, so it holds no progressive item:
            # the game gives that item, and a progressive copy would be the next of its order (with
            # the packs unshuffled and a random order, the Heli-Pack came last, behind itself).
            name = self.vanilla_item(row)
            if self.shuffled(row):
                name = self.item_name(name)
            if name == GOLD_BOLT and self.shuffled(row) and gold_left is not None:
                if gold_left <= 0:
                    name = BOLT_PACK
                gold_left -= 1
            item = self.create_item(name)
            if row.kind == "gold_vendor" and item.advancement and name != GOLD_BOLT:
                # A gold weapon, or a progressive weapon's second copy, opens nothing its weapon
                # does not: no rule asks for a gold weapon. As progression it needed a place that
                # holds progression, and the cases it comes from hold none, so with few pools
                # shuffled the fill ran out of places (10 more progression items than before).
                item.classification = ItemClassification.useful
            if self.shuffled(row):
                (self.own_progression if own and item.advancement else self.multiworld.itempool).append(item)
            else:
                self.get_location(row.name).place_locked_item(item)

        if self.starting_vendor:
            pools = (self.own_progression, self.multiworld.itempool)
            wanted = self.item_name(self.starting_vendor_item)
            item = next(item for pool in pools for item in pool
                        if item.player == self.player and item.name == wanted)
            for pool in pools:
                if item in pool:
                    pool.remove(item)
                    break
            self.get_location(self.starting_vendor).place_locked_item(item)

    def set_rules(self) -> None:
        set_rules(self)

    def places_own_progression(self) -> bool:
        # The main fill never retries, and it can dead-end when the progression has few places to
        # go. Alone, this world's locations are all it has anyway, so nothing is lost placing it in
        # pre_fill, where it can try again; in a multiworld, only a world short of places does this.
        if self.multiworld.players == 1:
            return True
        rows = [row for row in self.location_rows() if self.shuffled(row)]
        places = sum(holds_progression(row, bool(self.options.gold_bolt_progression))
                     or (self.options.shuffle_gold_weapons and row.kind == "gold")
                     for row in rows)
        keys = sum(self.create_item(self.vanilla_item(row)).advancement for row in rows)
        return places - keys < ROOM_FOR_KEYS

    def get_pre_fill_items(self) -> list[Item]:
        return self.own_progression

    def pre_fill(self) -> None:
        keys = self.own_progression
        if not keys:
            return
        spots = list(self.multiworld.get_unfilled_locations(self.player))
        for _ in range(KEY_FILL_ATTEMPTS):
            left = self.random.sample(keys, len(keys))
            fill_restrictive(
                self.multiworld,
                CollectionState(self.multiworld),
                self.random.sample(spots, len(spots)),
                left,
                single_player_placement=True,
                lock=True,
                allow_partial=True,
                name=f"{self.game} progression",
            )
            if not left:
                self.own_progression = []
                return
            for spot in spots:
                if spot.item is not None:
                    spot.item.location = None
                    spot.item = None
                    spot.locked = False
        # Something else forbids these places (a plando, say): the main fill takes it from here.
        self.multiworld.itempool += keys
        self.own_progression = []

    def fill_slot_data(self) -> Mapping[str, Any]:
        return {"npc_infobot_checks": 1, "starting_planet": PLANETS.index(self.starting_planet),
                # The orders as item ids, which the mod gives a progressive item's next item by.
                "pack_order": [ITEM_NAME_TO_ID[name] for name in self.pack_order],
                "nanotech_order": [ITEM_NAME_TO_ID[name] for name in self.nanotech_order],
                **self.options.as_dict(
            "shuffle_gadgets",
            "shuffle_packs",
            "shuffle_helmets",
            "shuffle_boots",
            "shuffle_weapons",
            "shuffle_vendor",
            "shuffle_gold_bolts",
            "shuffle_infobots",
            "shuffle_skill_points",
            "starting_weapons",
            "shuffle_gold_weapons",
            "shuffle_items",
            "start_in_new_game_plus",
            "random_starting_planet",
            "pack_size_gold_bolts",
            "pack_size_bolts",
            "metal_bolt_multiplier",
            "enable_bolt_multiplier",
            "vendor_logic",
            "progressive_weapons",
            "progressive_packs",
            "progressive_nanotech",
        )}
