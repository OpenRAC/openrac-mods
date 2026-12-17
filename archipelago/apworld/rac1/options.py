# SPDX-License-Identifier: GPL-3.0-or-later
# The player's options: the item randomizer's settings (item-randomizer/openrac-mod.json), as
# Archipelago options. A pool turned off keeps its game's own items where they are.
from dataclasses import dataclass

from Options import Choice, DefaultOnToggle, OptionGroup, PerGameCommonOptions, Range, StartInventoryPool, Toggle


class ShuffleGadgets(DefaultOnToggle):
    """The gadgets NPCs and pickups give: the Swingshot, Trespasser, Hydrodisplacer, Metal Detector,
    PDA and Hologuise."""
    display_name = "Shuffle gadgets"


class ShufflePacks(DefaultOnToggle):
    """The Heli-Pack, Thruster-Pack and Hydro-Pack."""
    display_name = "Shuffle packs"


class ShuffleHelmets(DefaultOnToggle):
    """The Sonic Summoner, Pilot's Helmet and O2 Mask."""
    display_name = "Shuffle helmets"


class ShuffleBoots(DefaultOnToggle):
    """The Grindboots and Magneboots."""
    display_name = "Shuffle boots"


class ShuffleItems(Toggle):
    """Shuffle the extra items, every entry in the game's Items menu: Hoverboard, Persuader, Bolt
    Grabber, Map-o-Matic, Platinum Zoomerator, Raritanium, CodeBot, Premium Nanotech and Ultra
    Nanotech. When off, all nine stay at their original locations. Requires OpenRAC interface 1.16+."""
    display_name = "Shuffle extra items"


class ShuffleWeapons(DefaultOnToggle):
    """The weapons NPCs and pickups give: the Suck Cannon, the Morph-o-Ray, the R.Y.N.O."""
    display_name = "Shuffle weapons"


class ShuffleVendor(DefaultOnToggle):
    """Each weapon the Gadgetron vendor sells is a location, at the weapon's price."""
    display_name = "Shuffle the vendor"


class ShuffleGoldBolts(DefaultOnToggle):
    """The gold bolts are locations, and gold bolts are items."""
    display_name = "Shuffle gold bolts"


class GoldBoltProgression(DefaultOnToggle):
    """With gold bolts shuffled, a gold bolt may hold progression, where its own requirements are
    met. Off: gold bolts never hold progression."""
    display_name = "Progression on gold bolts"


class ShuffleInfobots(DefaultOnToggle):
    """Shuffle Infobots and NPC coordinate rewards, including the Plumber and Batalia purchases.
    The first flight from Veldin to Novalis remains fixed."""
    display_name = "Shuffle infobots"


class ShuffleSkillPoints(Toggle):
    """The 30 skill points are locations too, and as many gold bolts join the items. Each asks for
    what its challenge takes, and may hold progression."""
    display_name = "Shuffle skill points"


class ShuffleGoldWeapons(Toggle):
    """Shuffle the ten gold-weapon case purchases into the multiworld. Each case still costs
    its retail bolts and four gold bolts. Gold weapons grant their base weapon and upgrade."""
    display_name = "Shuffle gold weapons"


class StartInNewGamePlus(Toggle):
    """Enable the game's New Game+ (challenge mode) after connecting to this slot.
    Start with a fresh Archipelago inventory; this does not import a completed save."""
    display_name = "Start in New Game+"


class StartingWeapons(Choice):
    """Choose your starting item.
    Vanilla: start with Bomb Glove.
    Shuffled: shuffle the starting location, with no guaranteed weapon.
    Non-Broken: one random normal or gold weapon besides the R.Y.N.O.
    Unrestricted: any one normal or gold weapon.
    Random Item: any one weapon (not the Drone Device), gold weapon, or, with gadgets shuffled, gadget.
    Non-Broken, Unrestricted and Random Item include gold weapons even when gold cases are not
    shuffled."""
    display_name = "Starting item"
    option_vanilla = 0
    option_shuffled = 3
    option_non_broken = 1
    option_unrestricted = 2
    option_random_item = 4
    default = 0


class RandomStartingPlanet(Toggle):
    """Skip Veldin and fly to a seeded planet with an item-free route. A ship-side
    vendor may instead hold a guaranteed local item that opens a route.
    The starting planet is fixed when the world is generated, including on reconnect."""
    display_name = "Random starting planet"


class PackSizeGoldBolts(Range):
    """How many gold bolts each gold bolt item gives. Larger packs put fewer gold bolt items in the
    pool, and bolt packs in the rest of their places. Always 1 when gold bolts are not shuffled."""
    display_name = "Gold bolt pack size"
    range_start = 1
    range_end = 40
    default = 8


class PackSizeBolts(Range):
    """How many bolts each bolt pack (the filler item) gives."""
    display_name = "Bolt pack size"
    range_start = 0
    range_end = 100000
    default = 15000


class MetalBoltMultiplier(Range):
    """How many times the bolts the Metal Detector digs up are multiplied."""
    display_name = "Metal Detector bolt multiplier"
    range_start = 1
    range_end = 100
    default = 35


class EnableBoltMultiplier(Range):
    """How many times every bolt you pick up is multiplied, outside New Game+ too. 1: no multiplier."""
    display_name = "Bolt multiplier"
    range_start = 1
    range_end = 20
    default = 5


class VendorLogic(Choice):
    """How the logic judges a purchase of 7,500 bolts or more.
    No Bolt Logic: the price is ignored; reaching the vendor is enough.
    All Bolts: the Metal Detector with somewhere to dig is enough; else the bolt packs received and
    the planets reachable must add up to well over the price.
    Only Metal Detector: the Metal Detector, and somewhere to dig with it."""
    display_name = "Vendor logic"
    option_no_bolt_logic = 0
    option_all_bolts = 1
    option_only_metal_detector = 2
    default = 1


class ProgressiveWeapons(Choice):
    """How a weapon and its gold version are given (with the gold weapon cases shuffled).
    Vanilla: a gold weapon does nothing until you have its weapon.
    Normal: each weapon and gold weapon is its own item; a gold weapon also gives its weapon.
    Progressive: one Progressive item per weapon, twice: first the weapon, then its gold version."""
    display_name = "Progressive weapons"
    option_vanilla = 0
    option_normal = 1
    option_progressive = 2
    default = 1


class ProgressivePacks(Choice):
    """Three Progressive Packs instead of the Heli-Pack, Thruster-Pack and Hydro-Pack, given in
    this order, the reverse, or a random order."""
    display_name = "Progressive packs"
    option_vanilla = 0
    option_progressive = 1
    option_progressive_reversed = 2
    option_progressive_random = 3
    default = 0


class ProgressiveNanotech(Choice):
    """Two Progressive Nanotech instead of the Premium and Ultra Nanotech, given in this order, the
    reverse, or a random order."""
    display_name = "Progressive nanotech"
    option_vanilla = 0
    option_progressive = 1
    option_progressive_reversed = 2
    option_progressive_random = 3
    default = 0


@dataclass
class RAC1Options(PerGameCommonOptions):
    shuffle_gadgets: ShuffleGadgets
    shuffle_packs: ShufflePacks
    shuffle_helmets: ShuffleHelmets
    shuffle_boots: ShuffleBoots
    shuffle_items: ShuffleItems
    shuffle_weapons: ShuffleWeapons
    shuffle_vendor: ShuffleVendor
    shuffle_gold_bolts: ShuffleGoldBolts
    gold_bolt_progression: GoldBoltProgression
    shuffle_infobots: ShuffleInfobots
    shuffle_skill_points: ShuffleSkillPoints
    shuffle_gold_weapons: ShuffleGoldWeapons
    random_starting_planet: RandomStartingPlanet
    starting_weapons: StartingWeapons
    start_in_new_game_plus: StartInNewGamePlus
    pack_size_gold_bolts: PackSizeGoldBolts
    pack_size_bolts: PackSizeBolts
    metal_bolt_multiplier: MetalBoltMultiplier
    enable_bolt_multiplier: EnableBoltMultiplier
    vendor_logic: VendorLogic
    progressive_weapons: ProgressiveWeapons
    progressive_packs: ProgressivePacks
    progressive_nanotech: ProgressiveNanotech
    start_inventory_from_pool: StartInventoryPool


OPTION_GROUPS = [
    OptionGroup("Starting game", [StartingWeapons, StartInNewGamePlus, RandomStartingPlanet]),
    OptionGroup(
        "Pools",
        [ShuffleGadgets, ShufflePacks, ShuffleHelmets, ShuffleBoots, ShuffleItems, ShuffleWeapons,
         ShuffleVendor, ShuffleGoldBolts, GoldBoltProgression, ShuffleInfobots, ShuffleSkillPoints,
         ShuffleGoldWeapons],
    ),
    OptionGroup("Bolts", [PackSizeGoldBolts, PackSizeBolts, MetalBoltMultiplier, EnableBoltMultiplier,
                          VendorLogic]),
    OptionGroup("Progressive items", [ProgressiveWeapons, ProgressivePacks, ProgressiveNanotech]),
]

OPTION_PRESETS = {
    "Only weapons and gold bolts": {"shuffle_gadgets": False, "shuffle_packs": False,
                                    "shuffle_helmets": False, "shuffle_boots": False,
                                    "shuffle_infobots": False},
}
