# Ratchet & Clank

## Where is the options page?

The [player options page for this game](../player-options) contains all the options you need to
configure and export a config file.

## What is randomized?

The gadgets and weapons NPCs and pickups give, the Gadgetron vendor's weapons, the gold bolts and
the planets' coordinates the infobots give, and with the `shuffle_skill_points` option the 30 skill
points. Each may hold an item of any world in the multiworld.

## What is the goal?

Beat Drek on Veldin.

## What does another world's item look like in the game?

The place gives nothing, and a line at the top of the screen says what was found and for whom.

## What does the logic expect?

Panda291's RAC1 world's rules (https://github.com/Panda291/Archipelago/tree/main/worlds/rac1), one
logic for every player: each place needs its own items, and for some one jumping pack or one weapon
of a kind. A purchase of 7,500 bolts or more also needs the bolts (the `vendor_logic` option): the
Metal Detector with somewhere to dig, or enough planets' bolts. A gold bolt holds progression only
with `gold_bolt_progression`. Every location's rule is in the world's `data.py` and `rules.py`.

With few places for progression (vendor slots off, or gold bolts kept out of it), this world keeps its own
progression among its own locations, so generation can't run out of places. Its other items still
go to the multiworld.

## Items-menu pool

Enable **Shuffle items** to include all nine entries in the game's Items category:
Hoverboard, Persuader, Bolt Grabber, Map-o-Matic, Platinum Zoomerator, Raritanium,
CodeBot, Premium Nanotech and Ultra Nanotech. It is off by default; off keeps all
nine at their original checks. This option is separate from Shuffle gadgets.
Both Nanotech purchases keep their costs, and the Persuader trade still consumes
Raritanium. The native mod needs OpenRAC interface 1.16 or newer and its save sidecar.
