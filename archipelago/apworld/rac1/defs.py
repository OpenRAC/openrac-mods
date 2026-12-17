# SPDX-License-Identifier: GPL-3.0-or-later
# The shapes of data.py's rows.
from typing import NamedTuple


class ItemData(NamedTuple):
    id: int
    name: str
    group: str  # "Gadgets", "Weapons", "Coordinates" or "Gold Bolts"
    progression: bool  # some location's rule needs it


class LocationData(NamedTuple):
    name: str
    id: int | None  # None: an event (an NPC's coordinates, the Persuader, the goal)
    kind: str  # "give", "vendor", "start", "infobot", "gold", "skill" or "fixed"
    planet: str
    pool: str | None  # the option that shuffles it; None for an event
    vanilla: str | None  # the item the game gives here; None for the goal
    hard: tuple[str, ...]  # what the place cannot be done without
    soft: tuple[str, ...]  # what the game's own route has there
    any: tuple[str, ...]  # one of these is needed, when there are any
    any2: tuple[str, ...]  # and one of these too, when there are any
    planets: tuple[str, ...]  # other planets the place takes
    costly: bool  # bought for more bolts than a player has early on
    pricey: bool  # a purchase to save up for
    goal: bool  # beating Drek
    no_progression: bool = False  # a gold bolt that holds progression only on expert
