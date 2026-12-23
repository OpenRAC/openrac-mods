"""Going Commando's logic for the item randomizer: the location table (src/rac2/locations2.inc) made
from the Archipelago world's rules, and RAC2_LOGIC.md made from that table.

    python tools/rac2_logic.py import --apworld <ArchipelagoRAC2>/apworld/rac2_openrac \
        --archipelago <Archipelago checkout>
    python tools/rac2_logic.py doc [--check]

`import` evaluates each rule of the APWorld (ArchipelagoRAC2's, from APRac2, MIT) with First Person
Mode Glitch In Logic at its first level, "No Glitches": the item randomizer has no glitch levels, so
a place needs what that level needs. Each rule is written as its smallest sets of items, and each
place also needs its planet's coordinates (and, for Tabora and Aranos Prison, what landing there
takes), as the APWorld's regions have it. The places are the APWorld's locations, every one of
them and no other: the places that give coordinates (the contract's PLANET_UNLOCK map) give the
game's with Shuffle coordinates off, so the solver walks the game's order of planets; the
Nanotech Boosts, the two OmniWrench upgrades and the Hypnomatic's three parts are places and items
as in the APWorld (a need of "3× Hypnomatic Part" is the three parts had).

`doc` reads only locations2.inc, so the document always says what the mod does; `--check` fails
while it is out of date (tests/rac2/logic_doc_test runs it).
"""
import argparse
import importlib
import itertools
import random
import re
import sys
import types
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TABLE = ROOT / 'src/rac2/locations2.inc'
DOC = ROOT / 'RAC2_LOGIC.md'
PARTS = '3× Hypnomatic Part'
MAX_WAYS = 8

# The three parts, as a need: a bit of its own past the items' (rando2.h R2_PARTS).
PARTS_BIT = 63
# The OmniWrench upgrades' places (ArchipelagoRAC2's wrench givers: Tabora's, then the prison's).
WRENCH = {'Tabora: OmniWrench 10000': 0, 'Aranos: OmniWrench 12000': 1}
GOAL = 'Yeedil: Defeat Mutated Protopet'
# The places the game writes the owned byte at itself, without GiveInventoryItem (rac2.c): Endako's,
# and Aranos Prison's plumber (item_seller_update: its "bought" byte is the Qwark Statuette's).
DIRECT = {2, 3, 4, 20, 49}
# The APWorld's own planet rules on top of the coordinates (Regions.py).
PLANET_EXTRA = {8: ('Heli-Pack', 'Swingshot'), 14: ('Gravity Boots', 'Levitator')}
# And its rules for a planet's places but some (Regions.py): Aranos Prison's need the Infiltrator,
# but for the plumber, whom the hero reaches without it.
PLACE_EXTRA = {14: (('Infiltrator',), {'Aranos: Plumber - Qwark Statuette'})}
# Never shuffled: none now. Todano's trade (the Qwark Statuette for the Armor Magnetizer) and Aranos
# Prison's plumber (the statuette) are places, and the two items are of the pool.
FIXED = set()
# Bought for very many bolts (exclude_very_expensive_items): required items only on Expert.
EXPENSIVE = {43, 44}
# What every vendor slot and the Hypnomatic's maker are: purchases, kept out of Relaxed's way on.
PRICEY_ITEMS = {55, 49}
CHALLENGE_BASE = {0x1000: 0, 0x2000: 3, 0x3000: 6}  # Feltzin, Hrugis Cloud, Gorn: 3 each
RACE_BASE = {0x4000: 0, 0x5000: 4}  # Barlow's and Joba's hoverbike races after the first: 4 each
ARENA_BASE = 0x6000  # the arenas' challenges after the story's: key the win count's byte of the story's


# ---- import ----

def load_world(apworld: Path, archipelago: Path):
    sys.path.insert(0, str(archipelago.resolve()))
    package = types.ModuleType('rac2_openrac')
    package.__path__ = [str(apworld.resolve())]
    sys.modules['rac2_openrac'] = package
    mod = lambda name: importlib.import_module('rac2_openrac.' + name)
    return mod('data.Items'), mod('data.Locations'), mod('data.Planets')


class Options:
    first_person_mode_glitch_in_logic = 0  # No Glitches
    randomize_megacorp_vendor = 1  # the Spiderbot Glove is an item (its slot gives it otherwise)
    randomize_gadgetron_vendor = 1
    extra_spaceship_challenge_locations = 1
    extra_hoverbike_race_locations = 1


class State:
    def __init__(self, items):
        self.items = set(items)
        self.multiworld = types.SimpleNamespace(worlds={1: types.SimpleNamespace(options=Options)})

    def has(self, name, player, count=1):
        return (name if count == 1 else f'{count}× {name}') in self.items

    def has_any(self, names, player):
        return any(n in self.items for n in names)

    def has_all(self, names, player):
        return all(n in self.items for n in names)


def minimal_sets(rule, pool):
    """Every smallest set of names from pool that passes rule."""
    passes = lambda items: rule is None or rule(State(items), 1)
    if passes(()):
        return [frozenset()]
    if not passes(pool):
        raise SystemExit(f'a rule no inventory passes: {rule}')
    relevant = set()
    orders = [sorted(pool), sorted(pool, reverse=True)]
    rng = random.Random(0)
    for _ in range(60):
        order = sorted(pool)
        rng.shuffle(order)
        orders.append(order)
    for order in orders:
        need = set(pool)
        for name in order:
            if passes(need - {name}):
                need.discard(name)
        relevant |= need
    found = []
    for size in range(len(relevant) + 1):
        for combo in itertools.combinations(sorted(relevant), size):
            combo = frozenset(combo)
            if not any(f <= combo for f in found) and passes(combo):
                found.append(combo)
    return found


def minimize(ways):
    ways = sorted(set(ways), key=lambda w: (len(w), sorted(w)))
    out = []
    for w in ways:
        if not any(o <= w for o in out):
            out.append(w)
    return out


def both(a, b):
    """Ways that meet a and b."""
    return minimize(x | y for x in a for y in b)


def import_table(apworld: Path, archipelago: Path):
    Items, Locations, Planets = load_world(apworld, archipelago)
    equipment = {v.name: v.offset for v in vars(Items).values()
                 if hasattr(v, 'offset') and type(v).__name__ in ('EquipmentData', 'WeaponData')}
    coords = {v.name: v.planet_number for v in Items.COORDS}
    coord_of = {planet: name for name, planet in coords.items()}
    pool = set(equipment) | set(coords) | {PARTS}
    rule_of = {}
    level_of = {}
    data_of = {}
    for planet in Planets.LOGIC_PLANETS:
        for loc in planet.locations:
            rule_of[loc.name] = minimal_sets(loc.access_rule, pool)
            level_of[loc.name] = planet.number
            data_of[loc.name] = loc

    # The coordinates' givers, as the game has them (the contract's PLANET_UNLOCK map, the
    # APWorld's ClientCheckLocations).
    givers = {}
    client = importlib.import_module('rac2_openrac.ClientCheckLocations') \
        if (apworld / 'ClientCheckLocations.py').exists() else None
    unlock = getattr(client, 'PLANET_UNLOCK_TO_LOCATION_ID', None) if client else None
    if unlock is None:
        import json
        contract = json.loads((apworld.parents[1] / 'data/aprac2-contract.json').read_text())
        names = {l['id']: l['name'] for l in contract['locations']}
        unlock = {r['game_value']: r['location_id']
                  for r in contract['check_maps']['PLANET_UNLOCK_TO_LOCATION_ID']}
    else:
        names = {l.location_id: l.name for l in data_of.values()}
    for planet, location in unlock.items():
        givers[planet] = names[location]

    # A planet's way there: its coordinates, and what landing takes (Regions.py).
    way = {0: [frozenset()]}
    for planet in sorted(set(level_of.values()) - {0}):
        way[planet] = [frozenset({coord_of[planet]} | set(PLANET_EXTRA.get(planet, ())))]
    giver_of = {name: planet for planet, name in givers.items()}

    def full(name):
        extra, spared = PLACE_EXTRA.get(level_of[name], ((), set()))
        need = way[level_of[name]] if name in spared else both(way[level_of[name]], [frozenset(extra)])
        return both(need, rule_of[name])

    parts = [n for n in rule_of if n.endswith('- Hypnomatic Part')]
    assert len(parts) == 3, parts

    pb = {}
    import json
    contract = json.loads((apworld.parents[1] / 'data/aprac2-contract.json').read_text())
    by_id = {l['id']: l['name'] for l in contract['locations']}
    for row in contract['check_maps']['PLAT_BOLT_OFFSET_TO_LOCATION_ID']:
        pb[by_id[row['location_id']]] = row['game_value']
    inventory = {by_id[r['location_id']]: r['game_value']
                 for r in contract['check_maps']['INVENTORY_OFFSET_TO_LOCATION_ID']}
    nanotech = {by_id[r['location_id']]: r['game_value']
                for r in contract['check_maps']['NANOTECH_OFFSET_TO_LOCATION_ID']}

    ram = types.SimpleNamespace(secondary_inventory=0, feltzin_challenge_wins=0x1000,
                                hrugis_challenge_wins=0x2000, gorn_challenge_wins=0x3000,
                                barlow_race_wins=0x4000, joba_race_wins=0x5000, game_flags=ARENA_BASE)
    rows = []
    races = []  # after every other place: a place's row is its index in a save (the Item Log's order)
    arenas = []  # and after the races

    def row(name, kind, level, key, vanilla, need, flags=()):
        names = sorted({n for w in need for n in w})
        bad = [n for n in names if n not in equipment and n not in coords and n != PARTS]
        assert not bad, (name, bad)
        if len(need) > MAX_WAYS:
            raise SystemExit(f'{name}: {len(need)} ways, more than {MAX_WAYS}')
        rows.append((name, kind, level, key, vanilla, need, flags))

    megacorp = list(Locations.MEGACORP_VENDOR_LOCATIONS)
    gadgetron = list(Locations.GADGETRON_VENDOR_LOCATIONS)
    for planet in Planets.LOGIC_PLANETS:
        for loc in planet.locations:
            name = loc.name
            need = full(name)
            if name == GOAL:
                row(name, 'R2K_GOAL', planet.number, 0, ('R2R_NONE', 0), need, ('R2F_GOAL',))
            elif name in giver_of and name not in inventory and name not in pb:
                key = giver_of[name]
                row(name, 'R2K_COORD', planet.number, key, ('R2R_COORD', key), need)
            elif name in inventory:
                item = inventory[name]
                kind = 'R2K_FIXED' if item in FIXED else ('R2K_DIRECT' if item in DIRECT else 'R2K_GIVE')
                flags = ('R2F_PRICEY',) if item in PRICEY_ITEMS else ()
                row(name, kind, planet.number, item, ('R2R_ITEM', item), need, flags)
            elif name in nanotech:
                row(name, 'R2K_NANOTECH', planet.number, nanotech[name], ('R2R_NANOTECH', 0), need)
            elif name in WRENCH:
                row(name, 'R2K_WRENCH', planet.number, WRENCH[name], ('R2R_WRENCH', 0), need)
            elif name in parts:
                row(name, 'R2K_PART', planet.number, parts.index(name), ('R2R_PART', 0), need)
            elif name in pb:
                row(name, 'R2K_PLATINUM', planet.number, pb[name], ('R2R_PLATINUM', 0), need)
            elif loc in megacorp or loc in gadgetron:
                item = loc.checked_flag_address(ram)
                flags = ['R2F_PRICEY'] + (['R2F_EXPENSIVE'] if item in EXPENSIVE else [])
                kind = 'R2K_MEGACORP' if loc in megacorp else 'R2K_GADGETRON'
                row(name, kind, planet.number, item, ('R2R_ITEM', item), need, tuple(flags))
            elif loc.enable_if is not None and loc.checked_flag_address(ram) & ~0xFFF == ARENA_BASE:
                arenas.append((loc.location_id, name, planet.number, loc.checked_flag_address(ram) & 0xFFF, need))
            elif loc.enable_if is not None and loc.checked_flag_address(ram) & ~0xFFF in RACE_BASE:
                at = loc.checked_flag_address(ram)
                races.append((name, planet.number, RACE_BASE[at & ~0xFFF] + (at & 0xFFF) - 1, need))
            elif loc.enable_if is not None:
                at = loc.checked_flag_address(ram)
                key = CHALLENGE_BASE[at & ~0xFFF] + (at & 0xFFF) - 1
                row(name, 'R2K_CHALLENGE', planet.number, key, ('R2R_BOLTS', 0), need)
            else:
                raise SystemExit(f'{name}: a location of no kind the item randomizer knows')
    for name, level, key, need in sorted(races, key=lambda r: r[2]):
        row(name, 'R2K_RACE', level, key, ('R2R_BOLTS', 0), need)
    for _, name, level, key, need in sorted(arenas):
        row(name, 'R2K_ARENA', level, key, ('R2R_BOLTS', 0), need)
    # Every location of the APWorld is a place, and nothing else is.
    assert sorted(r[0] for r in rows) == sorted(rule_of), set(rule_of) ^ {r[0] for r in rows}
    return rows, dict(equipment, **{PARTS: PARTS_BIT}), coords


def write_table(rows, equipment, coords):
    ids = dict(equipment)
    macro = lambda n: ('P_' if n in coords else 'I_') + re.sub(r'[^A-Z0-9]+', '_', n.upper()).strip('_')
    out = ['/* SPDX-License-Identifier: GPL-3.0-or-later',
           ' * Generated by tools/rac2_logic.py import from the Going Commando Archipelago world',
           ' * (ArchipelagoRAC2, from APRac2, MIT): do not edit by hand. Each row: name, kind, level,',
           ' * key, vanilla reward, flags, then its ways (any one of them is enough): the items each',
           " * needs, then the planets' coordinates each needs. RAC2_LOGIC.md is made from this file. */",
           '']
    used = sorted({n for r in rows for w in r[5] for n in w if n in equipment}, key=lambda n: ids[n])
    planets = sorted({n for r in rows for w in r[5] for n in w if n in coords}, key=lambda n: coords[n])
    for n in used:
        out.append(f'#define {macro(n)} R2_BIT({ids[n]}) /* {n} */')
    for n in planets:
        out.append(f'#define {macro(n)} R2_PLANET({coords[n]}) /* {n} */')
    out.append('')

    def part(w, of, order):
        return ' | '.join(macro(n) for n in sorted((n for n in w if n in of), key=order)) or '0'

    for name, kind, level, key, vanilla, need, flags in rows:
        items = ', '.join(part(w, equipment, lambda n: ids[n]) for w in need)
        places = ', '.join(part(w, coords, lambda n: coords[n]) for w in need)
        out.append(f'    {{"{name}", {kind}, {level}, {key}, {{{vanilla[0]}, {vanilla[1]}}}, '
                   f'{" | ".join(flags) or "0"}, {len(need)}, {{{items}}}, {{{places}}}}},')
    out.append('')
    for n in used + planets:
        out.append(f'#undef {macro(n)}')
    TABLE.write_text('\n'.join(out) + '\n', encoding='utf-8', newline='\n')
    print(f'wrote {TABLE.relative_to(ROOT)}: {len(rows)} places')


# ---- doc ----

KINDS = {
    'R2K_GIVE': 'NPC or pickup',
    'R2K_DIRECT': 'NPC or pickup',
    'R2K_FIXED': 'Not shuffled',
    'R2K_PLATINUM': 'Platinum bolt',
    'R2K_MEGACORP': 'Megacorp vendor',
    'R2K_GADGETRON': 'Gadgetron vendor',
    'R2K_CHALLENGE': 'Extra spaceship challenge',
    'R2K_COORD': 'Coordinates',
    'R2K_NANOTECH': 'Nanotech Boost',
    'R2K_WRENCH': 'OmniWrench upgrade',
    'R2K_PART': 'Hypnomatic Part',
    'R2K_GOAL': 'Goal',
    'R2K_RACE': 'Extra hoverbike race',
    'R2K_ARENA': 'Extra arena challenge',
}
PLANETS = ['Aranos', 'Oozla', 'Maktar Nebula', 'Endako', 'Barlow', 'Feltzin System', 'Notak',
           'Siberius', 'Tabora', 'Dobbo', 'Hrugis Cloud', 'Joba', 'Todano', 'Boldan',
           'Aranos Prison', 'Gorn', 'Snivelak', 'Smolg', 'Damosel', 'Grelbin', 'Yeedil']
JUMP = {'Heli-Pack', 'Thruster-Pack'}


def read_table():
    text = TABLE.read_text(encoding='utf-8')
    names = dict(re.findall(r'#define ([IP]_\w+) R2_(?:BIT|PLANET)\(\d+\) /\* (.+?) \*/', text))
    rows = []
    for m in re.finditer(r'\{"(.+?)", (R2K_\w+), (\d+), (\d+), \{(\w+), (\d+)\}, ([\w |]+), (\d+), '
                         r'\{(.*?)\}, \{(.*?)\}\},', text):
        names_of = lambda w: {names[t] for t in w.split(' | ') if t != '0'}
        ways = [frozenset(names_of(a) | names_of(b))
                for a, b in zip(m.group(9).split(', '), m.group(10).split(', '))]
        rows.append({'name': m.group(1), 'kind': m.group(2), 'level': int(m.group(3)),
                     'key': int(m.group(4)), 'reward': m.group(5), 'flags': m.group(7), 'ways': ways})
    return rows


def describe(ways):
    if ways == [frozenset()]:
        return '—'
    common = frozenset.intersection(*ways)
    rest = [w - common for w in ways]
    # Heli-Pack or Thruster-Pack, the rest the same: *Jump*.
    jump = False
    if len(ways) == 2 and {frozenset(r) for r in rest} == {frozenset({'Heli-Pack'}),
                                                           frozenset({'Thruster-Pack'})}:
        jump, rest = True, []
    text = ', '.join(sorted(common) + (['*Jump*'] if jump else []))
    if rest and len(ways) > 1:
        alts = ' *or* '.join(', '.join(sorted(r)) if len(r) == 1 else '(' + ', '.join(sorted(r)) + ')'
                             for r in rest)
        text = (text + ' + ' if text else '') + '(' + alts + ')'
    return text


def holds(row):
    kind, flags = row['kind'], row['flags']
    if kind in ('R2K_FIXED', 'R2K_GOAL'):
        return '—'
    if kind == 'R2K_PLATINUM':
        return 'with *Mandatory items on platinum bolts*' + (', not on Relaxed' if 'PRICEY' in flags else '')
    if 'EXPENSIVE' in flags:
        return 'Expert only'
    if 'PRICEY' in flags:
        return 'Standard, Expert'
    return 'every Logic'


def render(rows):
    lines = [
        '# Going Commando item randomizer logic',
        '',
        '<!-- Generated by tools/rac2_logic.py doc from src/rac2/locations2.inc: do not edit by hand. -->',
        '',
        "What each place needs in the item randomizer's Going Commando seeds. The places are the "
        "Archipelago world's locations (ArchipelagoRAC2, from APRac2), every one and no other, and "
        "the needs are its rules with no glitches: the first-person "
        'movement glitch is never in logic. Two places differ from APRac2: Maktar: Jamming Array - '
        'Platinum Bolt also needs *Jump*, and Snivelak: Rescue Angela takes no glitch (APRac2 counted '
        'it from a glitch level it did not mean).',
        '',
        '## How to read the list',
        '',
        "**Always** is what a place needs on every Logic: its planet's coordinates included (Tabora "
        'also needs the Heli-Pack and the Swingshot to land, and Aranos Prison the Gravity Boots and the '
        "Levitator; its places but the plumber the Infiltrator too). *3× Hypnomatic Part* is the Hypnomatic's three parts, "
        'items of the pool as APRac2 has them. All listed items are needed unless a '
        'rule says *or*; *Jump* is the Heli-Pack or the Thruster-Pack. A dash: nothing.',
        '',
        "**The pool** is APRac2's: what the shuffled places give in the game, the coordinates, the "
        'Nanotech Boosts, the two OmniWrench upgrades (each one the next level of the wrench) and '
        'the three Hypnomatic Parts. A game starts with its two starting weapons (*Starting weapons*); '
        'the Lancer and the Gravity Bomb join the pool in place of a starting weapon the pool has.',
        '',
        "**Coordinates.** With *Shuffle coordinates* off, each planet's coordinates are where the game "
        "gives them (the *Coordinates* places; Oozla's at the start), so a place also needs what the "
        "places on the way to it need: the Planets table says where each planet's coordinates are. "
        "With it on, the *Coordinates* places may hold anything, every planet's coordinates are in "
        'the pool, and a game starts at the Ship Shack with the coordinates of three random planets '
        'of Oozla, Maktar Nebula, Endako, Feltzin System, Notak and Todano.',
        '',
        '**Holds required items** says on which Logic the place may hold something the way on needs:',
        '',
        '- *every Logic*: Relaxed, Standard and Expert.',
        '- *Standard, Expert*: a purchase. Relaxed keeps what you need out of every purchase, except '
        'an item the game sells itself (the Spiderbot Glove, the Hypnomatic), which may be at another.',
        '- *Expert only*: the RYNO II\'s and the Zodiac\'s slots, the most expensive purchases '
        '(APRac2\'s Exclude Very Expensive Items, now part of Logic).',
        '- *with Mandatory items on platinum bolts*: a platinum bolt\'s place holds what you need only '
        'with that setting on. Otherwise it holds a weapon, a platinum bolt or a bolt pack.',
        '',
        '**Kind** is when the place is shuffled: an NPC or pickup with *Shuffle gadgets* or *Shuffle '
        'weapons* (by what the game gives there), coordinates with *Shuffle coordinates*, a platinum '
        'bolt with *Shuffle platinum bolts*, the Nanotech Boosts, the OmniWrench upgrades and the '
        'Hypnomatic Parts always (APRac2 has them in every seed), the '
        'vendors with *Randomize Megacorp Vendor* and *Randomize Gadgetron Vendor*, and the extra '
        'spaceship challenges with *Extra Spaceship Challenge Locations*, the extra hoverbike races '
        'with *Extra Hoverbike Race Locations* and the extra arena challenges with *Extra Arena Challenge '
        'Locations* (they give a bolt pack in the game\'s place). Places not shuffled give what the game gives there, and the logic counts it.',
        '',
        'Goal: Yeedil: Defeat Mutated Protopet.',
        '',
        '## Planets',
        '',
        '| Planet | Coordinates, in the game | Landing also needs |',
        '|---|---|---|',
    ]
    givers = {r['key']: r['name'] for r in rows if r['kind'] == 'R2K_COORD'}
    for level, planet in enumerate(PLANETS):
        if level == 0:
            continue
        land = {8: 'Heli-Pack, Swingshot', 14: 'Gravity Boots, Levitator'}.get(level, '—')
        lines.append(f"| {planet} | {givers.get(level, 'the start')} | {land} |")
    lines += ['| Ship Shack | ' + givers.get(24, '—') + ' (with *Start at the Ship Shack*: the start) | — |', '']
    for level, planet in enumerate(PLANETS):
        here = [r for r in rows if r['level'] == level]
        if not here:
            continue
        lines += [f'## {planet}', '',
                  '| Location | Kind | Always | Holds required items |',
                  '|---|---|---|---|']
        for r in here:
            lines.append(f"| {r['name']} | {KINDS[r['kind']]} | {describe(r['ways'])} | {holds(r)} |")
        lines.append('')
    return '\n'.join(lines)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='command', required=True)
    i = sub.add_parser('import')
    i.add_argument('--apworld', required=True, type=Path)
    i.add_argument('--archipelago', required=True, type=Path)
    d = sub.add_parser('doc')
    d.add_argument('--check', action='store_true')
    a = p.parse_args()
    if a.command == 'import':
        write_table(*import_table(a.apworld, a.archipelago))
        a.check = False
    text = render(read_table())
    if getattr(a, 'check', False):
        if (DOC.read_text(encoding='utf-8') if DOC.is_file() else '') != text:
            print('RAC2_LOGIC.md is out of date: run tools/rac2_logic.py doc', file=sys.stderr)
            return 1
        print('RAC2_LOGIC.md matches locations2.inc')
        return 0
    DOC.write_text(text, encoding='utf-8', newline='\n')
    print(f'wrote {DOC.relative_to(ROOT)}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
