# SPDX-License-Identifier: GPL-3.0-or-later
# The items: every gadget, weapon, planet's coordinates and gold bolt some location gives; the bolt
# pack, the filler; and the progressive items that stand for a set of them.
from BaseClasses import Item, ItemClassification

from .data import GAME, ITEMS
from .defs import ItemData
from .gold_weapons import GOLD_BASE_IDS, GOLD_ITEMS, GOLD_WEAPONS, BASE_ITEMS
from .npc_infobots import NPC_ITEMS

GOLD_BOLT = "Gold Bolt"
BOLT_PACK = "Bolt Pack"
PROGRESSIVE_PACK = "Progressive Pack"
PROGRESSIVE_NANOTECH = "Progressive Nanotech"

# The packs and the nanotech in the order their progressive items give them, before the option's
# order (reversed or random) is applied.
PACKS = ("Heli-Pack", "Thruster-Pack", "Hydro-Pack")
NANOTECH = ("Premium Nanotech", "Ultra Nanotech")

# One progressive item per weapon with a gold version: the weapon, then its gold version.
PROGRESSIVE_WEAPONS: dict[str, tuple[str, str]] = {
    "Progressive " + BASE_ITEMS[i].name: (BASE_ITEMS[i].name, "Gold " + BASE_ITEMS[i].name)
    for i in GOLD_BASE_IDS}

# The ids: AP_BASE + 0x500 on, past the special items (ap_ids.h).
EXTRA_ITEMS = (
    ItemData(0x52430500, BOLT_PACK, "Bolts", False),
    ItemData(0x52430501, PROGRESSIVE_PACK, "Progressive", True),
    ItemData(0x52430502, PROGRESSIVE_NANOTECH, "Progressive", False),
) + tuple(ItemData(0x52430600 + i, "Progressive " + BASE_ITEMS[i].name, "Progressive",
                   BASE_ITEMS[i].progression) for i in GOLD_BASE_IDS)

ALL_ITEMS = ITEMS + GOLD_ITEMS + NPC_ITEMS + EXTRA_ITEMS

ITEM_TABLE: dict[str, ItemData] = {item.name: item for item in ALL_ITEMS}

ITEM_NAME_TO_ID: dict[str, int] = {item.name: item.id for item in ALL_ITEMS}

ITEM_NAME_GROUPS: dict[str, set[str]] = {}
for _item in ALL_ITEMS:
    ITEM_NAME_GROUPS.setdefault(_item.group, set()).add(_item.name)

ITEM_NAME_GROUPS["Gold Weapons"] = set(GOLD_WEAPONS)
ITEM_NAME_GROUPS["Packs"] = set(PACKS)
ITEM_NAME_GROUPS["Helmets"] = {"Sonic Summoner", "Pilot's Helmet", "O2 Mask"}
ITEM_NAME_GROUPS["Boots"] = {"Magneboots", "Grindboots"}

FILLER = BOLT_PACK


class RAC1Item(Item):
    game = GAME


def classification(item: ItemData) -> ItemClassification:
    if item.progression:
        return ItemClassification.progression
    if item.name in (GOLD_BOLT, BOLT_PACK):
        return ItemClassification.filler
    return ItemClassification.useful
