# Item randomizer

Shuffles what Ratchet & Clank gives out, for OpenRAC's native port on either disc: the gadgets and
weapons NPCs and pickups give, the weapons the Gadgetron vendor sells, the gold bolts and the
planets' coordinates the infobots carry. Each seed is a new route through the game, and every seed
can be finished: what you need is only ever placed where you can get it without it. A seed gives
the same game on either disc. With the mod off, the game is the PlayStation 2 game.

## In a multiplayer party

The item randomizer is a gameplay mod: every player needs the same version and the same settings
as the host, or the join is refused and the game says which differ. **Seed**, **Spoiler log** and
**Show what the vendor gives** are not compared: everyone plays the host's seed, so every game has
the same placement, and the other two are your own.

An item another player found comes to you as that item, and the place it was found in is used up in
your game too: you never pay for the same reward twice. The place that item comes from in the
unshuffled game still holds its own reward. A gold bolt found in a place other than a gold bolt's
counts only for the player who found it (see [What is not known](#what-is-not-known)).

## Playing

Install it from the launcher's **Mods** tab (**Add from a link**:
`https://github.com/OpenRAC/openrac-mods`), switch it on, choose its settings
and start a **new game**.

| Setting | Default | |
|---|---|---|
| Seed | blank | A **seed code** someone shared (`4ZRJ-6HB7-H6Q5`: it carries their settings, so you play their game), or any word (`ratchet`: the same word with the same settings gives the same game). Blank: a random seed, rolled the first time and kept for your next starts; to roll another, type any word, or delete `seed.txt` in the data folder below. Codes from before version 2 no longer work: their game cannot be made again |
| New games only | on | The mod changes only a game started with it: a **new game** started with it on, or a save that game made (the save carries the seed's tag). A save from a game started without it, or with another seed, plays as the game does, so a playthrough is never changed partway; the log says why. Off: such a save is randomized from where it is |
| Start in New Game+ | off | RAC1 only: enables New Game+ and the Goodies menu for this randomized save, without granting gold weapons or completed-save inventory. Selected separately from the seed code |
| Logic | Standard | RAC1: every setting asks the same of each place (Panda291's rules); this decides only where what you need may be put. **Standard**: never in the costly purchases (the shady salesman, the Visibomb Gun, the Tesla Claw, the Ultra Nanotech, the gold-weapon cases, ...). **Relaxed**: not in those or the Premium Nanotech either, and early in the game's own route. **Expert**: anywhere, as Panda291's world puts it; with **Vendor logic** on, Expert plays as that world does, the purchases opened once you can pay. Going Commando: see [Going Commando](#going-commando) |
| Shuffle gadgets | on | The Heli-Pack, the Swingshot, the Magneboots, the Grindboots, ... from NPCs and pickups |
| Shuffle packs, Shuffle helmets, Shuffle boots | on | RAC1, with Shuffle gadgets: off keeps the Heli-Pack, Thruster-Pack and Hydro-Pack (packs), the Sonic Summoner, Pilot's Helmet and O2 Mask (helmets), or the Grindboots and Magneboots (boots) where the game has them. See [Panda291's options](#panda291s-options) |
| Shuffle weapons | on | The Suck Cannon, the Morph-o-Ray, the R.Y.N.O. |
| Shuffle the vendor | on | RAC1: each weapon the vendor sells is a slot: buying it, at its price, gives what the seed put there (Going Commando: the two Randomize Vendor settings) |
| Shuffle items | off | RAC1: shuffle every entry in the Items menu (listed below), independently of gadgets. Requires OpenRAC interface 1.16 or newer. |
| Shuffle gold bolts | on | A gold bolt may be anywhere, and a gold bolt's place may hold any other reward. The pause screen counts the gold bolts you have found, wherever they were |
| Mandatory items on gold bolts | on | RAC1, with Shuffle gold bolts: a gold bolt's place may hold something you need to go on, only where that bolt's own requirements are met. Off: no gold bolt holds what you need to go on, as before. Carried in seed codes as a `G:` prefix |
| Shuffle gold-weapon cases | off | RAC1 only: shuffle ten gold upgrades and their cases; open the Novalis shop without New Game+ |
| Shuffle infobots | on | Pickup Infobots and NPC coordinate rewards join the pool in new RAC1 seeds |
| Shuffle skill points | off | RAC1: the 30 skill points give rewards too, and 30 more gold bolts join the shuffle |
| Vendor logic | No Bolt Logic | RAC1: how a purchase of 7,500 bolts or more is judged. **All Bolts**: the Metal Detector and somewhere to dig, or enough planets open. **Only Metal Detector**: the Metal Detector and somewhere to dig |
| Progressive weapons, packs, nanotech | Normal, Vanilla, Vanilla | RAC1: progressive rewards that give a set in order: a weapon then its gold version (with gold cases shuffled), the three packs, the two nanotech |
| Gold bolt pack size | 1 | RAC1, with Shuffle gold bolts: how many gold bolts each gold bolt reward gives; the places left over give bolt packs |
| Bolt pack size, Bolt multiplier, Metal Detector bolt multiplier | 15000, 1, 1 | RAC1: a bolt pack's bolts, and how many times a bolt picked up (or dug up with the Metal Detector) counts. Not in seed codes |
| Show what the vendor gives | on | A line above the picture says what buying a weapon at the vendor gives you. Off: buying is a surprise |
| Starting weapons | Vanilla | RAC1: **Vanilla**: start with the Bomb Glove. **Shuffled**: shuffle the starting location, with no guaranteed weapon. **Non-Broken**: one random normal or gold weapon besides the R.Y.N.O. **Unrestricted**: any one normal or gold weapon. **Random Item**: any weapon but the Drone Device, any gold weapon, or with gadgets shuffled one of six gadgets. See [Starting weapons](#starting-weapons) |
| Spoiler log | on | Writes where everything is, and a way through, to the data folder |
| Item puzzles win when started | off | Going Commando only: an Electrolyzer or Infiltrator puzzle you start (Triangle at it) is won at once, as if you had played it (what it opens opens, and it is saved). Nothing is solved before you start it |

The game's log names the seed's code at each start (`seed 4ZRJ-6HB7-H6Q5 (new), standard`): share
that code. All placement settings are in it. New Game+ mode, the spoiler log and the vendor's line are selected separately.

**The mod's page** (**Mods > Item randomizer > Open** in the launcher) has three tabs. **Received**
lists what the randomizer has given, the most recent at the top, by seed. **Spoiler** shows the
spoiler log of the seed the last game started with, covered until you ask to see it, with a tick by
each place that has given its item. **Playthrough** shows the log's playthrough on its own, step
by step (Ratchet & Clank's spheres, Going Commando's way through), covered and ticked the same
way. Each game has its own: the page shows the game whose **Mods**
tab opened it. The mod writes both into the page's store, `mod-tools/item-randomizer` beside the
data folder: `received.json` and `received-rac2.json` (the end of `received.txt` and
`received-rac2.txt`, the whole history, in the data folder), and `spoiler-rac1.json` and
`spoiler-rac2.json`. With **Spoiler log** off, the tabs say so.

**The data folder** holds `seed.txt` (the seed a blank setting rolled) and `spoiler-<code>.txt` (a code's `:` written `_`), one
per seed. It is the folder OpenRAC gives each mod, `mod-data/item-randomizer` beside the memory
cards, never beside the game:

| System | Folder |
|---|---|
| Android | Files app: **OpenRAC > Mod files > item-randomizer** (or Settings > **Open Files**) |
| macOS | `~/Library/Application Support/OpenRAC/mod-data/item-randomizer` |
| Linux | `~/.local/share/openrac/mod-data/item-randomizer` (or under `$XDG_DATA_HOME`) |
| Windows | `%LOCALAPPDATA%\openrac\mod-data\item-randomizer` |

(`OPENRAC_MOD_DATA_DIR` in the environment names another.) Before 2.4.1 the folder was
`dev.openrac.launcher/mods/item-randomizer` in the same per-user data folder (on Android hidden in
the app's storage); a seed remembered there is carried over at the first start, and old spoiler
logs stay there. With an OpenRAC older than mod interface 1.11 the mod still uses that old folder.

**Saves.** What you have found is the game's own record, and where everything is comes from the
seed. The mod also saves NPC-coordinate and gold-case checks through OpenRAC's mod save data. Its **seed's tag** is set when a new game starts with
it (Ratchet & Clank: chunk 24 of the save, a word no code of the game reads or writes; Going
Commando: chunk 5's `+0xC0`). So a save made with the mod **belongs to its seed**: load it with the
same seed code and settings. With **New games only** on (the default) a save with no tag (a game
started without the mod) or another seed's tag plays as the game does, and the log says
`this game was not started with the item randomizer` or `started with another seed`: start a new
game, or put that seed's code in the settings. With the mod off, a save made with it loads as a
save of the game, with the items you had. Saves from before version 2 belong to a seed that can no
longer be made: start a new game. Ratchet & Clank saves from before 2.4.0 have no tag: they play as
the game does unless New games only is off.

**What stays as the game has it.** The OmniWrench, ammo and ordinary bolts; the Persuader unless
**Shuffle items** is on.

**RAC1 reward presentation.** With the companion [OpenRAC changes](https://github.com/OpenRAC/OpenRAC/pull/540),
vendors and world pickups show their actual reward's model, name and icon.
The approved item profiles set each model's position, scale, rotation and spin center. Native
vendor weapons retain their original presentation. Long vendor names fit the left display.
NPC handoff models and story scenes remain the game's; purchase prompts name the reward.

World pickups play the reward's Gold Bolt, weapon purchase demo, or Infobot animation where
available. Infobots show the received coordinates' video and close before gameplay resumes.
NPCs keep their original scenes. Leaving a vendor plays only the last purchased reward's animation.
Gold-case purchases play their reward at the room center, then return the hero to the case.

**Compatibility.** Existing seed codes retain their placement and fixed NPC coordinates.
New codes also record whether NPC coordinates, gold cases and the Items menu are shuffled. Seed codes override
launcher pool switches. The NPC pool requires OpenRAC mod-save support (interface 1.16);
presentation requires interface 1.22. Older hosts continue to support
legacy seeds and give an update message when a code needs the extra pools. RAC2 is unchanged.
Live adjustment editors, catalogs, teleport helpers and screenshot tools are not included.

**What you will notice.**

- Orxon starts with Clank until his part is done, even if you already have the O2 Mask: two things
  are found there. Once Ratchet has his infobot or the gold bolt behind the Visibomb Gun, he rides
  Clank's elevator too.
- The Hydro-Pack does not go on your back when you get it: it comes on by itself in the water.

**Where to look when you are stuck.** Places that need something say so, as in the game. A few that
surprise people:

- Skid's agent on Aridia gives his reward only after you have won the Hoverboard race on Rilgar.
- The resort owner on Pokitaru gives his reward once the Blarg ships are shot down: that takes the
  Thruster-Pack, for the jet garage's switch, and the Pilot's Helmet, to fly.
- Gemlik's towers fall to the Devastator or the Visibomb Gun. With the vendor shuffled, these two can
  come from anywhere.
- Drek's Fleet's tanker takes the Hydro-Pack and the O2 Mask.

## How it works

For modders and the curious. The parts:

| File | |
|---|---|
| [src/logic.c](src/logic.c) | the locations: each NPC, pickup, vendor slot, infobot and gold bolt, its planet, what it gives in the game, the order the game's route reaches it in, what it needs, and the game's own words for it |
| [src/seed.c](src/seed.c) | the seed code and the random numbers |
| [src/solver.c](src/solver.c) | the placement (an assumed fill), the playthrough check and the spoiler log |
| [src/config.c](src/config.c) | the settings into the seed's settings |
| [src/item_randomizer.c](src/item_randomizer.c) | the mod: the hooks |
| [src/discs.h](src/discs.h) | what differs between the discs: addresses and names |
| [tools/disc_facts.py](tools/disc_facts.py) | reads every infobot and gold bolt off each disc's levels, into [tests/data/discs.tsv](tests/data/discs.tsv) |

**The locations come from the decompilation.** Every call of the game's `grant_inventory_item`
(GiveItem) and `unlock_planet` in OpenRAC's `games/rac1`, the function around it and the test it
makes before it gives; the gold bolt's update; the vendor's stock (`init_level_item_inventory`, its
table of one new weapon per planet). Which planet each is on, the infobots' planets and trigger slots
and the gold bolts' slots are read from each disc's level data, and they are the same on both.

**What a place needs comes from the game's own words.** The levels' text has the mission list and the
help messages, and they say it: "Destroy Blarg ships for O2 Mask", "You need a Hoverboard to race",
"To progress any further in this area, you must have a Gadgetron Hydrodisplacer". Each row of
logic.c quotes what it rests on. A row asks for too much rather than too little: asking for too much
narrows the shuffle, too little strands a player. What the game does not say is taken from what its
route carries there (`WALK`). Nothing says what each gold bolt takes, so each gold bolt's row asks
for what reaching it takes in play (the number is its slot in the level data: "gold bolt 1" is slot
0, and collecting one logs its name). With **Mandatory items on gold bolts** a gold bolt may hold what
the way on needs, except the ones marked `NOPROG` below Expert; without it none does.

**What a location's "had" state is.** The game keeps it, in its save:

| Location | The game's byte |
|---|---|
| an NPC, a pickup, a vendor slot, the starting Bomb Glove | the item's *obtained* byte (`items_acquired[id]`): GiveItem sets it, and most pickups test it before they appear |
| an infobot | its trigger slot (`saved_mission_state[mission + level * 16]`), which the game sets right after the infobot's `unlock_planet` |
| a gold bolt | its byte (`gold_bolts_collected[level * 4 + slot]`) |

The items the player *owns* are the other array (`item_available`), which the hero, the menus and
the vendor read. The mod gives a reward's item through the game's own GiveItem (its starting ammo,
the quick select) and then puts that item's obtained byte back: it is that item's own location's.

**What the player reads.** A level's text holds only that level's messages, so the banner GiveItem
shows for an item of another level reads "Paradox: This message does not exist". The mod keeps the
banner as it was around GiveItem and `unlock_planet`, and writes the banner's text itself from the
names every level has, in the player's language, when the player is back in control. It writes it
again for a few ticks, over the banner the game's own code shows next for the item it thinks it gave.

**The hooks** (OpenRAC's hook points, by name and permanent id):

| Hook point | Id | What the mod does |
|---|---|---|
| `Item_Give` | `rac1.item.give` | the location of the item the game gives gives its reward; the location is marked had. After a purchase the hero holds the reward (or, for a reward with no store demo, the weapon held before), never the slot's own weapon |
| `Planet_Unlock` | `rac1.planet.unlock` | inside an infobot's update: the infobot's reward instead of its planet. Elsewhere (NPCs, the planet arrived at) the game's |
| `Vendor_InitLevelStock` | `rac1.vendor.init_level_stock` | a level's start: gives back a reward a save lost, and takes the had states as they are; with the starting gear shuffled, the Bomb Glove is taken back out of the stock and the double-tap weapon when it was not the reward |
| `Vendor_BuildItemList` | `rac1.vendor.build_item_list` | the stock as the menu sees it: slots not bought for sale, bought ones as their reward's ammo; the cursor stays on the list and the item is drawn again |
| `Vendor_OpenMenu` | `rac1.vendor.open_menu` | refuses the Gadgetron PDA when no ammunition rows are available |
| `Vendor_MenuUpdate` | `rac1.vendor.menu_update` | the line above the picture over a slot |
| `Ammo_ChooseDrop` | `rac1.ammo.choose_drop` | a crate's drop chooses from the same stock as the menu |
| `GoldBolts_CountCollected` | `rac1.gold_bolt.count_collected` | with gold bolts shuffled: the gold bolt rewards had |
| `Moby_Infobot_Update` | `rac1.moby.infobot.update` | the infobot tests its planet's flag before it appears: while it runs, the flag shows the infobot's had state |
| `Moby_Helga_Update`, `Moby_RobotQwark_Update`, `Moby_BigAl_Update`, `Moby_Bob_Update`, `Moby_Edwina_Update`, `Moby_PilotsHelmet_Update`, `Moby_Class23_Update` | `rac1.moby.quest_giver.update`, `.moby914.`, `.guide.`, `.moby90.`, `.edwina.`, `.moby1290.`, `.pickup.` | these test *owned* rather than *obtained*: while each runs, its item's owned byte shows its had state, so that Helga is still there when you have the Swingshot from elsewhere. The helmet's pickup also hands the hero the helmet to wear: undone when it gave something else |
| `Moby_Class22_Update`, `Ship_InitTransition` | `rac1.moby.moby22.update`, `rac1.ship.init_transition` | Orxon starts Clank's part only without the O2 Mask: these two see none until it is done |
| `Help_Request` | `rac1.help.request` | a tutorial of the item the game thinks it gave is left out when it gave another |

`Help_Request` and `Ship_InitTransition` need an OpenRAC of interface 1.14; an older one refuses to
load the mod and says which hook point it lacks.

**The fill.** The rewards that open the way (the gadgets some place needs, and the planets'
coordinates) are placed first, one by one in a random order: the game is played through as if you
already had every such reward not yet placed, and the reward goes to a random empty place that
playthrough reaches. What is left fills the rest at random. The result is played through again from
the start, sphere by sphere (the spoiler log prints that playthrough), and refused if the end cannot
be reached or if any reward is left where it cannot be had. The random numbers are SplitMix64, and
everything is integer arithmetic on fixed tables: a seed is the same game on every computer and on
either disc.

**The seed code** is 60 bits in Crockford's base 32: the format, the difficulty, the starting gear,
the pools, a 40-bit seed and an 8-bit checksum, so a mistyped code is refused (the log says so and
the seed is read as a word). Format 2 is the table of version 2.

## Tests

```sh
ctest --test-dir build -R item_randomizer
build/item-randomizer/item_randomizer_solver_test 100000 0    # more seeds: COUNT FIRST
```

- `seed`: every setting survives the code, codes are read loosely and a mistyped one is refused,
  fixed values for the code and the random numbers;
- `solver`: the tables hold together, the game's own placement can be finished at every difficulty,
  every seed of every setting is solved, beatable and strands nothing, the same seed gives the same
  placement, a placement only moves the shuffled rewards among the shuffled places, progression keeps
  out of the purchases each difficulty rules out and out of gold bolts unless the setting lets it in
  (and out of the marked ones but on expert), and one fixed seed's placement
  hash (the same on macOS, Linux and Windows); `solver_sweep` does that for 5,000 seeds of each of the
  192 settings;
- `table`: every infobot and gold bolt of both discs has its row and every row its moby; the
  requirements the game states are pinned; each softlock an earlier table allowed is built by hand and
  must be refused, and in solved placements every gadget moved behind a place that needs it must be
  seen;
- `settings`: the launcher's settings into the seed's settings, and the manifest declares every key
  the mod reads;
- `load`: the library as the port loads it, against a host of the test's own: its refusals, its hook
  points and their signatures, and each hook against a game memory that behaves as the game's bytes
  do: every vendor slot bought over 13 seeds and every kind of reward, the banner, equipping, a reward
  lost to a save, a party's item spending its place, Orxon, the helmet, tutorials and drops; and New
  games only: a new game gets the tag and is randomized, a tagged save is, and a save with no tag or
  another seed's is the game's own throughout (challenge mode keeps the tag it had).

## What is not known

- What each gold bolt really takes is from play, not the game's words: a row that asks for too little
  could strand a player when a gold bolt holds what the way on needs.
- Rows without the game's own words are the route's (`WALK`): they may ask for more than a place takes.
- In a party, a gold bolt given by a place that is not a gold bolt's counts in the finder's game only:
  the game has no byte for it that a party shares.
- The second run of challenge mode: places can be had again, and give what you own already.

## What it needs

An OpenRAC with the item hook points above and the behaviour catalogue's. An older one refuses the
mod with the reason ("this OpenRAC cannot hook Item_Give").
Going Commando's PAL and v2.00 discs need an OpenRAC whose ports have the givers' hook points on
those discs too (OpenRAC #390); an older one refuses the mod the same way. Going Commando also needs
the equip hook point, `rac2.item.equip` (SDK 1.14.3).

RAC1 vendor safety: empty filtered vendors cannot be opened, and buying the last row starts
the normal menu closing transition. The Gadgetron PDA opens only when ammunition is available,
including ammunition generated for owned weapons. These protections cover NTSC-U and PAL v2.00
and require an OpenRAC build with `Vendor_OpenMenu` (OpenRAC/OpenRAC#422).

A planet's new vendor weapon is for sale as soon as its coordinates are unlocked, at whichever
vendor Ratchet is at: finding Kerwan's coordinates on Aridia puts the Blaster in Aridia's vendor,
without travelling to Kerwan. Landing there later does not list it twice.

When Bomb Glove is not owned, stale starting equipment and Circle/Triangle shortcuts fall back
to the wrench. An owned Bomb Glove (kept starting gear or a reward) works normally. This guard
also respects the save/seed gate.

## Going Commando

The same mod plays Ratchet & Clank: Going Commando on its three discs: NTSC-U v1.01 (`SCUS_972.68`,
the first release), PAL (`SCES_516.07`) and the Greatest Hits USA v2.00. The givers' hook points are
the same on each (OpenRAC gives each disc's copy of them), and [src/rac2/discs2.h](src/rac2/discs2.h)
has where each disc keeps what the mod reads and writes; the placement and a seed code are the same
on all three. Its code is in `src/rac2/`. The seed, Logic, New games only, Shuffle gadgets, Shuffle
weapons and the spoiler log are shared with Ratchet & Clank; the settings below are Going
Commando's own, and the launcher shows each game only its own. They are the Archipelago world's
options (ArchipelagoRAC2's yaml), by the same names.

| Setting | Default | |
|---|---|---|
| Starting weapons | Vanilla | **Vanilla**: the Lancer and the Gravity Bomb. **Balanced**: two random weapons about as strong. **Non-Broken**: two besides the RYNO II and the Zodiac. **Unrestricted**: any two level-1 weapons. Where a starting weapon is shuffled, the Lancer or the Gravity Bomb takes its place |
| Shuffle platinum bolts | on | The 40 platinum bolts join the pool. The platinum bolts you can spend are the ones you have had as rewards |
| Mandatory items on platinum bolts | on | With platinum bolts shuffled: a platinum bolt's place may hold an item you need to go on. Off: only weapons, platinum bolts and bolt packs |
| Randomize Megacorp Vendor | off | Each weapon the Megacorp vendor sells is a slot that gives something else. A planet's slots are for sale once you have its coordinates (or are on it), at every planet's vendor, the one you are at too. The slots for sale are listed first, then ammunition |
| Show what places give | on | Going Commando: the game names what a shuffled place gives (off: the game's own words, a reward a surprise): a vendor's slot under the cursor (its name and description), an NPC's sale (its prompt), a spaceship challenge's reward line, a hoverbike race's reward line ("Prize: X": the first race's, and races 2 to 5's with Extra Hoverbike Race Locations), the Giant Clank pads', the Jamming Array portal's Dobbo's Facility Terminal's, Notak's worker bots', Joba's Shady Salesman's, Damosel's Hypnotist's and Aranos Prison's plumber's prompts (": X" after them), and the arenas' challenge titles (Maktar's Electrolyzer, Joba's Gravity Boots and Infiltrator). Aranos Prison's plumber and Todano's Qwark Statuette trade are places of Shuffle gadgets (the Qwark Statuette and the Armor Magnetizer join the pool; trading keeps the statuette). An item in the game's own words; needs the hook point `rac2.text.by_id` |
| Randomize Gadgetron Vendor | off | The same for the Gadgetron vendor's slots, Barlow's: for sale once you have Barlow's coordinates |
| Extra Spaceship Challenge Locations | off | Every spaceship challenge gives a reward (a bolt pack in the game's place) the first time you win it |
| Extra Arena Challenge Locations | off | Every arena challenge on Maktar Nebula and Joba gives a reward (a bolt pack in the game's place) the first time you win it, its menu names it in the box of the times you won, until you win it, and every challenge can be chosen from the start (needs OpenRAC mod API 1.40). The New Game+ challenges (Maktar's last two, Joba's last two) are not places; the Heavy Lancer and Mini-Nuke challenges show once the Lancer or the Gravity Bomb is upgraded, and the logic asks for the weapon |
| Extra Hoverbike Race Locations | off | Every hoverbike race on Barlow and Joba gives a reward (a bolt pack in the game's place) the first time you win it; its menu's Prize line names it ("Prize: X") |
| Shuffle coordinates | off | Every planet's coordinates join the pool, and the 20 places that give coordinates (Notak's telescreen too) give something else. A game starts at the Ship Shack with the coordinates of three random planets of Oozla, Maktar Nebula, Endako, Feltzin System, Notak and Todano (APRac2's starting planets) |
| Start at the Ship Shack | off | A new game skips the tutorial: the tutorial's weapons are given, Oozla goes on the ship's map and you fly to Slim Cognito's Ship Shack. A game that plays the tutorial anyway goes to the Ship Shack when it leaves Aranos. Always on with Shuffle coordinates |
| Skip Wupash Nebula | on | The Wupash Nebula ship section is skipped |
| Enable Bolt Multiplier | off | The bolt multiplier works without New Game+ |
| Remove Revisit Rewards Change | off | Enemies give the same bolts and experience when you come back to a planet |
| Remove Kill Rewards Degradation | off | An enemy kind's rewards do not drop each time you kill one |
| Remove Arena Rewards Degradation | off | An arena challenge's kills give as much experience as the planet's other enemies, about 4 points on Maktar Nebula and 12 on Joba (5 in its timed swarm challenges), however many you kill (the game gives about 1 to 3, and less once a challenge's kills pass its cap); arena bolts are a fixed amount either way |
| Free Challenge Selection | off | Every hoverbike and spaceship challenge can be chosen right away |
| Nanotech / Weapon XP Multiplier | 100 | The experience for nanotech and weapon levels, in percent (20..600, 30..600) |
| Extended Weapon Progression | off | Level-2 weapons upgrade to level 3 and 4 with experience, as in New Game+, each upgrade with the game's message (the RaC1 weapons' third versions their own). A weapon's experience bar is red while its version has experience to reach, else blue (needs the hook point `rac2.item.colors`) |
| Ship Shack buttons | L1+R1+L2+R2+Start | Hold all buttons before the last +, then press the last, to fly to Slim Cognito's Ship Shack. `Off` turns it off |

The first seven are in the seed code; the rest are gameplay settings a party compares (the Ship Shack
buttons are your own). APRac2's First Person Mode Glitch In Logic is not an option: the logic never
counts on the glitch. Its Exclude Very Expensive Items is part of **Logic** here: on Relaxed and
Standard the RYNO II's and the Zodiac's slots never hold what you need, on Expert they may.

**Logic.** [RAC2_LOGIC.md](RAC2_LOGIC.md) lists every place, what it needs and where what you need
may be. The needs are the Archipelago world's (ArchipelagoRAC2, from APRac2, MIT) at its first
glitch level, "No Glitches", made into `src/rac2/locations2.inc` by `tools/rac2_logic.py import`;
the document is made from that table by `tools/rac2_logic.py doc`, and a test fails while it is out of
date. The places are the Archipelago world's 124 locations, every one and no other, and the pool is
its own: what the shuffled places give in the game, with the 10 Nanotech Boosts, the 2 OmniWrench
upgrades and the 3 Hypnomatic Parts (their places are shuffled in every seed, as in APRac2). The
starting weapons are a game's from its start, not places. Each place needs its planet's coordinates
(Tabora and Aranos Prison also what landing there takes), and the places that give coordinates are
places of their own: with Shuffle coordinates off they give the game's, so the planets keep the
game's order. The Hypnotist needs the three parts. Two places differ from
APRac2: *Maktar: Jamming Array - Platinum Bolt* also needs the Heli-Pack or the Thruster-Pack, and
*Snivelak: Rescue Angela* takes no glitch. Where what you need may be:

- Relaxed: not at a purchase (the vendors' slots, the Hypnotist), except an item the game sells
  itself (the Spiderbot Glove), and never at the RYNO II's or the Zodiac's slot.
- Standard: purchases too, but not the RYNO II's or the Zodiac's slot.
- Expert: anywhere.
- A platinum bolt's place only with *Mandatory items on platinum bolts*.

Coordinates count as what you need, so the same rules keep them out of purchases on Relaxed.

The spoiler log is `spoiler-rac2-<code>.txt` in the mod's data folder (a code's `:` written `_`); a
blank seed gives **each new game its own seed** (with your settings), the one played last remembered in
`seed-rac2.txt` and every one in `seeds-rac2.txt`, so a save loaded goes on with its own seed. A
seed code or a word in the setting is every new game's seed. **Seed codes** for Going Commando start with `C` and two
characters for its own settings (`C3K:4ZRJ-6HB7-H6Q5`). Codes from before 2.7 are refused: their
placement cannot be made again. Start a new game, or clear the Seed setting.

**How the game is changed** (`src/rac2/rac2.c`):

- GiveInventoryItem (`rac2.item.give`): a shuffled place gives its reward once, through the game's
  own routine (owned, ammo, the vendor's list, quick select). A line over the game names the reward.
- EquipItem (`rac2.item.equip`): where a giver puts its item in Ratchet's hand after the give, he
  takes the reward, and nothing when it is not yours to hold.
- Twelve givers test their own item's owned byte before they give it (`rac2.moby.*.update`): while
  their update runs they are shown the place's state instead; Endako's and Barlow's level starts too.
- Endako sets the Grindboots and Clank's packs itself: on Endako, such a byte you do not hold is
  that place had now; it is taken back and the reward given.
- Platinum bolts: the game keeps a byte per bolt picked up; one that turns on is that place had, and
  its reward is given. The count the game reads (`rac2.collectibles.platinum_count`) is the
  platinum bolts had as rewards.
- The vendors (`rac2.vendor.build_list`, `rac2.vendor.price`): the list shows the slots the game
  would sell now (its own stock and the planets reached) not yet bought, each with the slot
  weapon's own model, at its price; buying one gives its reward.
- The extra spaceship challenges: a challenge's first win (the game's own count) is that place had.
- The extra hoverbike races: a race's first win (the game's own count, Barlow's and Joba's) is that place had.
- The extra arena challenges: a challenge's first win (the game's own count, a byte of the story's) is that place had.
- Nanotech Boosts and Hypnomatic Parts: the game keeps a byte per boost and per part picked up; one
  that turns on is that place had. The hero's collection progress
  (`rac2.hero.update_collection_progress`) counts the boosts had as rewards, the Hypnotist the parts
  had as rewards, and a part's pickup (`rac2.moby.hypnomatic_part.update`) is shown no Hypnomatic.
- The OmniWrench upgrades' sellers (`rac2.moby.tabora_wrench.update`,
  `rac2.moby.prison_wrench.init`): while they run, the wrench shows the level each sells from (or
  the one it sold, once had); a sale is that place had. An upgrade had raises the wrench a level.
- Coordinates (`rac2.planet.unlock`): where the game puts a planet on the ship's map (a giver, a
  scene, a challenge), that place is had and its reward given instead. Each level's load puts its
  own planet there too; with Shuffle coordinates that passes only for a planet whose coordinates you
  have (and the Ship Shack), so arriving somewhere by a scene does not unlock it.
- Start at the Ship Shack: at a game's first tick on Aranos the tutorial's weapons are given, the
  start's coordinates put on the map, and the hero flown to the Ship Shack (`play_travel`); a game
  that leaves Aranos for another level is flown there from that level.
- Starting weapons: at a new game's first tick the two weapons are given, and the Lancer and the
  Gravity Bomb you did not start with are taken away; the tutorial's pickups of them give nothing.
- Each level's start gives back any reward had that is missing (not in Aranos Prison, whose cell
  takes the packs away on purpose).
- The game tweaks are ArchipelagoRAC2's (`src/rac2/rac2_tweaks.inc`), on a game of this seed.
- In a party, the host's seed counts, as in Ratchet & Clank.
- Which NPC, pickup and wrench places are had (and that the starting weapons were given) is kept in the save itself, in progress bytes no code reads
  (chunk 5, `0x1395B8 + 0xC0`..`+0xC7` on NTSC-U, `0x139638 + 0xC0` on PAL: the seed's tag and a bit
  per place); the vendors' slots bought are in OpenRAC's mod save data with the seed's tag; platinum
  bolts, challenges, Nanotech Boosts and Hypnomatic Parts are the game's own records.
- New games only: a game is changed only when its progress has this seed's tag. A new game gets it
  at its first tick in a level (its clock, chunk 4, is zero, and no save on a card has a zero clock).

**What it needs.** The gives and the givers work on the stable launcher. Shuffle platinum bolts and
the two vendors need the hook points named above, which only the OpenRAC dev launcher has for now:
with one of them on, an older OpenRAC refuses the mod and says which. The vendors also need mod save
data (interface 1.16). Of the tweaks, Free Challenge Selection and Remove Revisit Rewards Change's
revisit bolts and experience need mod API 1.40, Enable Bolt Multiplier `rac2.combat.count_kill` and
Extended Weapon Progression `rac2.weapon.level_up`; without them that tweak is off, the log says so,
and the rest plays on. Shuffle coordinates needs `rac2.planet.unlock` and mod save data (the
coordinates' places had are kept there with the vendors' slots); Start at the Ship Shack needs the
hook point too, and is off without it. Every seed needs the hook points of the Nanotech Boosts,
the parts and the wrench sellers named above (the dev launcher's for now); an OpenRAC without them
refuses the mod and says which.

**Not yet.** The game's own "you got" words for the reward (a giver of coordinates still says its
planet's). Tests: `tests/rac2/solver_test.c` (every
seed of every setting beatable, the pool, where what you need may be, the codes) and
`tests/rac2/load_test.c` (the library against a host and memory of its own, on each disc's
addresses: the gives, the givers, platinum bolts, the vendors, the challenges, the starting
weapons, the tweaks, the Ship Shack buttons, the Ship Shack start, the coordinates, the Nanotech
Boosts, the wrench sellers and the parts, a party, old
codes and New games only).

## History

- 2.9.0: Going Commando: an Extra Hoverbike Race Locations option: Barlow's and Joba's races 2 to 5
  each give a reward the first time you win them (a bolt pack in the game's place), and their Prize
  line names it ("Prize: X", without the bolts the race pays too). Barlow's first race gives its
  reward when it is won, with Feltzin on the map already too. An Extra Arena Challenge Locations
  option: Maktar's and Joba's arena challenges past the story's (20, the New Game+ ones aside) each
  give a reward the first time you win them, their menu names it in the box of the times won until
  you do, and every arena challenge can be chosen from the start. Both are in the seed code (its
  prefix's ninth and tenth bits: codes without them are as before). Joba's Cage Match (the
  Infiltrator's) and its Arachnoid Battle, Hazard Cage Match and Impossible Challenge need the
  Gravity Boots in the logic (the cage's walls), so an older code may place differently. A Remove
  Arena Rewards Degradation option gives an arena challenge's kills the planet's other enemies'
  experience, and never less.
- 2.8.6: Going Commando: Oozla's Dynamo pickup lets you move again when you have the Dynamo already, or
  have seen its hint: the scene that shows how it is used plays every time.
- 2.8.5: Going Commando: with Clank's part of Endako done and neither the Heli-Pack nor the
  Thruster-Pack, you are put on the teleporter at the level's end, by Slim Cognito's ship.
- 2.8.4: Going Commando: a spaceship race won without all its rings names the platinum bolt's reward
  ("All Rings: X") above the reward line, in the box; it was drawn over the box's edge (NTSC-U v1.01).
- 2.8.3: Going Commando: Remove Revisit Rewards Change no longer takes the bolts and experience of the
  enemies that are only there when you come back to a planet (42, on Barlow, Notak and Todano).
- 2.8.2: Going Commando: the Thruster-Pack had without the Heli-Pack is Clank's pack at once, also when
  a level began with no pack at all (he kept the Heli-Pack on, and it could not be changed).
- 2.8.1: Going Commando: on Endako, a player without the Swingshot is put on the teleporter pad at
  the end of the Swingshot course once Clank's apartment has given its reward; Triangle there goes
  to the ship. With the Swingshot, the course plays as before.
- 2.8.0: Ratchet & Clank: Panda291's options (Shuffle packs, helmets, boots and skill points,
  Vendor logic, Progressive weapons, packs and nanotech, Gold bolt pack size, Bolt pack size, Bolt
  multiplier, Metal Detector bolt multiplier, Random Item start), carried in seed codes as an `X:`
  prefix; Ratchet rides Clank's Orxon elevator once his path is done; the lines after an NPC's
  gift or a pickup ("You got the Gadgetron PDA") name the reward the place gave; Logic's text says
  what it does since Panda291's rules.
- 2.7.9: Going Commando: a Skip Clank sections option. When the hero becomes Clank on Endako or on
  Aranos Prison (the cell, then the swap by the lift), Clank is put at his section's end and the
  game ends it there, as if he had walked: its scene plays and Ratchet comes back.
- 2.7.8: Going Commando: the Item puzzles win when started option (off by default): an Electrolyzer or
  Infiltrator puzzle you start is won at once, by the game's own win; nothing is solved before.
- 2.7.7: Going Commando: the scene at Fizzwidget, Boldan's path's end, plays when Aranos Prison's
  coordinates came from another place (Boldan's own copy of the reward trigger, held like Todano's
  Rocket Silo and Oozla's store-end scene).
- 2.7.6: Going Commando: Siberius's truck door to the Thief stays open when Tabora's coordinates came
  from another place (the level reads Tabora's map byte; it is off there until the Thief is beaten).
- 2.7.5: Going Commando: a Raritanium Multiplier setting, 1 to 30 (1, the default, is the game's
  own): each Raritanium picked up counts that many times.
- 2.7.4: Going Commando: the spaceship challenges' race menu names its platinum bolt's reward too
  ("All Rings: X"), and each reward is on a line of its own: the first challenge's after its
  description, the race's two as the box's last lines (on NTSC; elsewhere after a space).
- 2.7.3: Going Commando: with Shuffle coordinates, the scene at the end of Oozla's Megacorp store
  (the place that gives Maktar Nebula's coordinates in the game) plays with Maktar on the map, as Todano's
  Rocket Silo does: it is Oozla's own copy of the reward trigger and deleted itself as Oozla loaded.
- 2.7.2: Going Commando: a giver's equip hands over its place's reward only when the hand holds it
  (a weapon or a hand-held gadget): the boots, the packs, the Levitator, the Mapper and the Box
  Breaker are kept but not put on. Oozla's Dynamo pickup equips its item, and Grindboots there
  left Ratchet unable to move.
- 2.7.1: Going Commando: a platinum bolt whose place gives something else is had as the hero
  touches it, with no pickup scene (the fade, the hero holding it up, the camera held): the game
  plays it unless the short at +0xC of the bolt's vars is set, and the mod sets it for those bolts.
- 2.7.0: the mod's page in the launcher: the items received, the newest first, the last game's
  spoiler log, and its playthrough in a tab of its own, for Ratchet & Clank and Going Commando.
- 2.7.17: Going Commando: Barlow's elevator stays down after the inventor's place is bought
  without the Thermanator owned, in the game too. The inventor's update deletes the inventor
  (`moby_mark_spawned`, state 0xFD) after a purchase and at each later level start, and OpenRAC
  knows no slot of a deleted moby, so the mod lost the elevator after the update and left it up.
  The elevator is now found before the update, from the disc's moby table, and the trigger bytes
  are put back in every slot of the level's array, a deleted moby's too. The Thruster-Pack had
  without the Heli-Pack is Clank's pack: he was left wearing the Heli-Pack (a level's start puts on
  the menu's choice, or the Heli-Pack until he has worn the Thruster-Pack), and with the Heli-Pack
  shown owned for hovering, its own moves worked. Now the choice, the pack the Hydro-Pack gives
  back and the pack worn are the Thruster-Pack, swapped as the game swaps it, until the Heli-Pack
  is had too. A notice with its reward after it fits its one-line bar (some 48 letters): too long, it
  loses "Thugs-4-Less " ("Sabotage the Jamming Array: A Platinum Bolt"), or is cut at a word; the
  reward is whole. The Jamming Array's end (its towers destroyed: Maktar: Deactivate Jamming Array)
  did not play with Barlow on the map already, given by another place: on the Jamming Array, that
  place not had, Barlow is off the map, and on it again anywhere else. The Glider had before
  Tabora no longer takes the player to the Canyon Glide's start at every landing: it shows not owned
  while Tabora loads and for 30 ticks after, as Maktar's Electrolyzer and Joba's Infiltrator do.
  Tabora's and Aranos Prison's wrench sellers' message ("Wrench Upgrade", "Your wrench has been
  upgraded!") names the reward their place gave, when it is no wrench upgrade; and a wrench
  upgrade got at another place says so in the game's words ("Your wrench has been upgraded!").
  Maktar's Photo Booth (Endako's coordinates) did not play with Endako on the map already: by
  the booth, its place not had, Endako is off the map, and the player's again away from it.
  Todano's Rocket Silo (Boldan's coordinates), Todano's own copy of the reward trigger, did not
  play with Boldan on the map already: its place not had, Boldan is off the map while Todano loads
  and for 30 ticks after.
  An Item Log at the bottom of the pause menu's Specials page (with an OpenRAC of interface 1.43
  that has ui_specials_item): each place had, its name on the left and what it gave on the right,
  the last had at the top (the order is kept in the save; places had before 2.7.17 come after, in
  the places' order). A ship planet's challenges after its story fight are "Feltzin: Challenge 2"
  to 4, the race's Platinum Bolt "Feltzin: Challenge 4 - Platinum Bolt".
- 2.7.16: Going Commando: Fizzwidget found on Boldan, the hero is flown on to the Ship Shack from
  Aranos Prison (with Shuffle coordinates, as after the Thief): Aranos Prison stays off the ship's
  map without its coordinates. Clank's packs are the player's again out of Aranos Prison, however
  he leaves (the cell takes them as it loads and gave them back only at the prison's end, so the
  Ship Shack's buttons or the trip on left a Heli-Pack or Thruster-Pack the game gave gone); the
  packs the cell gives, escaped before, are not kept.
  The places kept in the mod save data (the coordinates', the vendors' and the Hypnomatic Parts')
  are kept in the game's own save too (its story bytes at +0xB8, by the seed's tag): Going
  Commando's OpenRAC host never gives a loaded save's mod data back, so they were forgotten at each
  load, and a reward of theirs (a pack among them) was not given again where the game took it.
  The notices that name a place's reward after them (the Giant Clank pads, Maktar's portal, Dobbo's
  Facility Terminal, the NPCs' sales) end with ": X" in place of " - Reward: X": the bar is one line
  and does not wrap, so a long notice and reward ran off its edge.
  A coordinates place's "Downloading coordinates to X" names its reward as a platinum bolt's
  does ("You got the Lancer!"), and a reward that is coordinates, wherever it is got, says the
  game's "Downloading coordinates to X" for its planet.
  Dobbo's Facility Terminal sells its place with Hrugis Cloud's coordinates already had (it was
  done as the level loaded, its robot and glide pad gone): its place not had, the teleporter to
  its room taken, Hrugis Cloud is off the ship's map and the terminal's sale starts again; out of
  the room (the teleporter back, the Ship Shack's shortcut), Hrugis Cloud is back on the map.
- 2.7.15: Going Commando: New Game's own save (the game writes it as the tutorial starts, before the
  seed's tag), loaded, is a new game of the seed: the tutorial skipped, to the Ship Shack (it played
  as the game does, untagged). Barlow's elevator stays down after the inventor's place is bought
  without the Thermanator owned (it went up: its resting state is already the raised one, and the
  purchase's group trigger raised it too); with the Thermanator, up as the game has it.
  New setting "Boldan Nanotech at any hour" (`boldan_nanotech_any_hour`, off by default): Boldan's
  clock-hidden Nanotech Boost shows at every odd hour, as the Boldan Nanotech mod has it. It needs
  OpenRAC's Boldan clock hook for the boost to show without a blink; on hosts without it, the boost
  is shown each frame.
  Joba's landing no longer puts the player at the arena's Infiltrator gate when the Infiltrator is
  owned from another place (the game does so as the Cage Match's Infiltrator leaves him there): as on
  Maktar with the Electrolyzer, it shows not owned while the level loads and for 30 ticks after.
  Barlow's landing no longer puts the player by the inventor when the Thermanator is owned, nor
  Oozla's by the Tractor Beam's seller when the Tractor Beam is (the game does so as they give them
  there, until the hero walks to that spot): with the item owned, the spot's story byte is set, so
  the player lands by his ship; Barlow's elevator still sees the Thermanator owned.
  The hoverbike race menus name the first race's reward: Barlow's "Prize: X + 2000 Bolts", Joba's
  "Prize: X" (in place of the game's "Prize: ?"). They never did: the port's text slots are past
  0x7FFFFFFF, and the line was put only for an address above 0; Joba also keeps its own race index.
  A platinum bolt's "You got" names the item of the one just picked up (it named the platinum bolt:
  the game asks for the text, and copies it into its message box, just before it marks the bolt
  got; the bolt is now the platinum bolt the hero touches). A Nanotech Boost's too, when the game
  marks it got before it asks.
  Extended Weapon Progression: the weapon in hand levels up with the game's upgrade animation (the
  mod levelled it up itself, at once, so the animation never played: the game plays it only for
  the weapon held, once the hero is ready, and skips the chained versions, flagged as challenge
  mode's). The game's update sees the held weapon's version unflagged; other weapons level up as
  before, without one, as the game's own do.
- 2.7.14: Going Commando: Aranos Prison's plumber's prompts name the reward in place of the
  "Captain Qwark action figure", as Notak's worker bots' do. The plumber no longer needs the
  Infiltrator in the logic (the hero reaches him without it); Aranos Prison's other places still do.
  A seed code from before 2.7.14 places its rewards differently now: start a new game with it (a
  save's places had would give their new rewards at once).
  The game's "You got the X!" (an item, a Hypnomatic Part, a platinum bolt, a Nanotech Boost got,
  Damosel's Mapper) names the reward the place gave. The gadgets menu counts the Hypnomatic Parts
  had as rewards, from anywhere (it counted the parts' pickups). Damosel's Hypnotist's count of parts
  says what they are for ("You need 2 more parts for a Nanotech Boost."), which fits his bar.
  Grelbin's Mystic's prompts name his place's reward in place of "the Hypnomatic part" ("You need
  16 Moonstones for a Platinum Bolt.").
- 2.7.13: Going Commando: with Shuffle coordinates, the Thief beaten on Siberius no longer leaves
  the player on Tabora: the game's trip there goes on to the Ship Shack, Tabora's coordinates had
  or not (Tabora stays off the map without them). Smolg's telescreen transmission seller's prompts
  name the reward in place of "telescreen transmission", as Notak's worker bots' do.
- 2.7.12: Going Commando: the arenas' "You have earned" screens (Maktar's Electrolyzer, Joba's
  Gravity Boots and Infiltrator) name the reward the challenge gave, in the item's colour. Joba's
  Infiltrator locks are open: the force field by the arena's way out, which goes up after the Cage
  Match, is off without the Infiltrator.
- 2.7.11: Going Commando: Notak's worker bots' prompts name the reward in place of their
  "transmission" ("Buy Sheepinator for 6,000 bolts."). The other notices' reward goes after them
  again without the game's line break byte (0x01), which the prompt bar shows as no line break.
- 2.7.10: Going Commando: a prompt that names the item it sells in colour (the Shady
  Salesman's, the Hypnotist's, Todano's trade) names the reward there instead ("Buy a Platinum Bolt
  for 20,000 bolts"): the prompt's bar is one line, and the reward after it ran off its edge. The
  other notices put "Reward: X" past the game's line break.
- 2.7.9: Going Commando with Shuffle coordinates: coordinates had from a platinum bolt, a
  Nanotech Boost or a spaceship challenge are on the ship's map's list again. The mod's map upkeep
  turned the planet's byte on before the game's unlock ran, and the game appends only a planet whose
  byte is off; the list is now mended each tick (a save that lost them gets them back, and a planet
  listed twice keeps its first place).
- 2.7.8: Going Commando: a spaceship planet's first challenge names its reward before its
  first win too: its menu draws no reward line then, so its description ends with "Reward: X".
- 2.7.7: Going Commando: landing on Maktar Nebula with the Electrolyzer (from another place) no
  longer puts the player by the bridges' Electrolyzer puzzle: the level's start sees it not owned.
- 2.7.6: Going Commando: a spaceship challenge's results name the reward it gave the first time
  ("You won Zodiac."), in place of its bolts or, for a planet's first challenge, its coordinates.
  Endako's Rescue Clank places count only when the rescue gives the packs (its own update,
  rac2.moby.endako_rescue.update): a Thruster-Pack or Heli-Pack owned from elsewhere no longer
  counts as the rescue at Endako's landing.
- 2.7.5: Going Commando: Show what places give works on OpenRAC's text slots, whose addresses
  are above 0x80000000 (the mod took them for none and kept the game's words everywhere); the
  first spaceship challenge on Feltzin, Hrugis Cloud and Gorn (the story's) names its place's
  reward on its "Reward:" line too, as the other challenges do; the rewards that aren't items
  are named with a capital ("A Platinum Bolt", "A Bolt Pack").
- 2.7.4: Going Commando: leaving Maktar Nebula's arena with the Electrolyzer's challenge won but
  no Electrolyzer (another place has it) puts the player by the taxi, not on the bridges' side.
- 2.7.1: Going Commando: Maktar Nebula's jamming array gives its place's reward and plays its
  scene when the player has Barlow's coordinates already (the challenge is a level of its own).
- 2.7.0: Going Commando takes the Archipelago world's logic (ArchipelagoRAC2's, No Glitches) and
  its options: platinum bolts (with Mandatory items on platinum bolts), both vendors as slots, the
  extra spaceship challenges, Starting weapons and the game tweaks, and the Ship Shack buttons.
  Shuffle coordinates (APRac2's coordinates and starting planets) and Start at the Ship Shack (the
  tutorial skipped). The places and the pool are APRac2's: its 124 locations, the Nanotech Boosts,
  OmniWrench upgrades and Hypnomatic Parts among them; the starting weapons are no longer places.
  Exclude Very Expensive Items is part of Logic (Expert lets the RYNO II's and the Zodiac's slots
  hold what you need). Each game's settings show only in that game. Going Commando codes start with
  `C`; its codes from before 2.7 are refused. [RAC2_LOGIC.md](RAC2_LOGIC.md) lists the logic.
- 2.4.1: the data folder is the one OpenRAC gives the mod, so on Android the spoiler log and the
  seed are in the Files app (OpenRAC > Mod files); the remembered seed comes along from the old
  folder.
- 2.4.0: **New games only** (on by default): the mod randomizes only a game started with it (a new
  game, or a save carrying its seed's tag) and leaves any other save as the game has it, so an
  update or a mod switched on can no longer change a playthrough partway. Ratchet & Clank saves
  now carry the tag too. Built against the mod SDK 1.14.4.

### Ratchet & Clank ammo drops

Crates retain the game's assigned first-break ammo. When the game rolls a new
ammo type, candidates include all owned weapons that support ammunition, even
when absent from the planet's vendor stock. The original selector retains its
low-ammo priority and Bomb Glove fallback. The real vendor stock is restored
after the call. Saves outside this seed retain the game's original behavior.

Gold-case shuffling retains the normal bolt price and four-Gold-Bolt cost, without requiring
ownership of the original base weapon. Received gold weapons grant the base weapon and upgrade.
Gold Bolt currency and progression stay outside cases. Case checks are saved separately from
upgrade ownership through OpenRAC interface 1.16. Older seed codes retain their exact placement;
new codes record this option. RAC2 is unchanged.
This gameplay change does not replace reward models, icons or animations.

Gold-case purchase prompts name the randomized reward and retain its bolt price plus
four Gold Bolts, including the retail formatted-price dialogue path.

### Saves during NPC rewards

An NPC may autosave while the mod shows it a location's collection state instead of the
item's ownership. Save preparation, autosaves and serialization use the real inventory;
nested save calls keep that inventory until the outer save returns. The NPC then sees
its collection state again. This prevents an original gadget being saved alongside a
randomized reward; it does not repair a save already carrying that gadget.

The release manifest lists hooks supported by the pinned SDK. Newer optional host hooks
are probed at runtime: `rac1.gold_bolt.count_unspent`, `rac1.vendor.draw_icons`, `rac1.vendor.draw_details`, `rac1.ui.icon_frame`, `rac1.ui.sprite.draw`, `rac1.npc.try_dialog`, `rac1.pickup.start_scene`, `rac1.gold_case.start_demo`.

### Kerwan door and return taxi

Big Al's door opens when his location is purchased or the player owns the Heli-Pack.
Owning the Heli-Pack does not collect Al's randomized reward. Helga's return taxi
remains available after buying her reward while the player lacks the Swingshot;
receiving the Swingshot elsewhere also disables that taxi. NPC collection flags
and real item ownership remain separate.

### Blarg: Fred's door to the shuttle

Buying Fred's reward on Blarg closes the door back to the shuttle until you grind, as the
game does after selling the Grindboots. When his reward is not the Grindboots and you do not
own them, the door opens again once his purchase scene ends, so you can return to the ship.
With the Grindboots owned, the game's own grind opens it.

### NPC reward interaction text

The **Reward text** option (`reward_text`) defaults to on. Turn it off to keep
the original NPC prompts. Reload the mod after changing this option. This is a
local display preference and does not change the seed or rewards.

Purchase prompts replace the vanilla reward name with the assigned item, e.g.
`Buy Devastator for 1,000 bolts` instead of `Buy Heli-Pack for 1,000 bolts`.
Other handoff prompts show `Reward: <item>`.
The native prompt, button and price are retained; long reward names are shortened
to fit the game's panel. This covers gadget sellers, quest/race reward NPCs and
NPC coordinates. Fixed rewards retain their vanilla names; collected randomized locations
stop advertising a reward. Archipelago shows the scouted item and its recipient,
or `Unscouted reward` until the room provides the scout.

This optional text feature needs OpenRAC interface **1.22** and its
`rac1.npc.try_dialog` / `rac1.text.msg_string` hooks (engine PR
[OpenRAC/OpenRAC#540](https://github.com/OpenRAC/OpenRAC/pull/540)). On older
hosts the mod retains native prompts. This feature does not change item pools,
rewards, prices, models or acquisition animations. In-game verification is pending.

Before the first Rilgar race win, the race starter's prompt is
`Triangle: Enter race - Reward: <reward>`. It returns to the native `Triangle: Enter race`
after that race's saved check is collected, including after saving/reloading.
Owning the reward from another source does not consume the race check. Randomized
race rewards use the optional Items pool from [#202](https://github.com/OpenRAC/openrac-mods/pull/202);
without that pool the prompt names the vanilla Platinum Zoomerator.

The Rilgar bouncer uses `Triangle: Bribe Bouncer with 4,000 bolts to get <reward>`.
The cost and insufficient-bolts message stay native; the name comes from his
coordinate-reward location (or its vanilla reward when not shuffled).

The reward-presentation engine includes the approved Zoomerator, Raritanium, Codebot, Premium Nanotech and Ultra Nanotech profiles for vendors, world pickups, Infobot pickups and gold cases. Same-game special rewards use their native Items-menu icons. These display profiles do not add special items to the shuffle pools. With Shuffle items on, Drek's Fleet's CodeBot pickup shows the model of its randomized reward until it is collected.

### Reward display options

Bolt Pack rewards use a crate labeled **BOLT** above **PACK** on every face, with the ordinary
bolt vendor icon. Their approved framing is independent of native crates and Gold Bolts and
requires [OpenRAC engine PR #1377](https://git.openrac.dev/OpenRAC/OpenRAC/pulls/1377).
The source classes, lettering, palette and frames are defined in the mods through the general
SDK `moby_visual_register` call. Build with an SDK containing that call (for a local dependency
build, `-DOPENRAC_SDK=<OpenRAC checkout>/sdk`). Older SDK builds and older hosts keep native
fallback models and never read the new table slot. The released SDK pin can advance once the
engine change has been released.

**Reward models** (`reward_models`) and **Reward text** (`reward_text`) both
default to on and can be selected independently. Models controls randomized
pickup/vendor models, inventory icons and receiving animations. Text controls
randomized NPC prompts and vendor item names. Turning either off restores its
original game presentation. Reload the mod after changing these local display
preferences; they do not change the seed, item pool, prices or rewards.

### Release publishing

A version requested in `.github/mod-releases/` (here **2.6.0**) is published by the
first successful `master` build: `item-randomizer-v2.6.0` with the mod archives and
checksums. The launcher index is then refreshed.
PR builds do not publish releases. The request in `.github/mod-releases/`
remains pending until a successful master build publishes its version tag.
Later builds skip that tag; a newer version needs a new release request.

### RAC1 Items menu pool

`shuffle_items` (Shuffle items, off by default) controls all nine entries in the
Items category: Hoverboard, Persuader, Bolt Grabber, Map-o-Matic, Platinum Zoomerator,
Raritanium, CodeBot, Premium Nanotech and Ultra Nanotech. When off, all nine remain
at their vanilla locations, even with Shuffle gadgets enabled. Weapons, gadgets,
Gold Bolts and coordinate rewards keep their own options.

The Rilgar race, Hoven Foreman, Drek's Fleet CodeBot, both Orxon Nanotech purchases
and Pokitaru Persuader trade can now give any shuffled reward. Retail costs and
Raritanium consumption remain in place. Ultra Nanotech grants eight maximum health;
receiving Premium afterward never lowers it. The solver requires the actual
Zoomerator for Skid's agent, Raritanium for the trade and CodeBot for Quartu vault access
(Quartu's gold bolt 2). The CodeBot itself needs the Hydro-Pack and the O2 Mask, not the Hologuise.

Collection checks are stored through OpenRAC interface 1.16's save-scoped mod data,
separately from inventory, in the same record as the gold-case and NPC checks. Keep the `.moddata` sidecar with the game save. New RAC1
seed codes encode the Items switch and its separate category (formats 6 to 13, with the
NPC-coordinate and gold-case switches); older codes (formats 2 to 5) retain their previous
pools and placement. RAC2 keeps its
existing format and has no Items option.

### Notification duration

New Game+ confirmations and Going Commando reward notices clear after three
seconds (150 PAL or 180 NTSC ticks). Vendor and gold-case hints stay visible
while the interaction refreshes them, then clear when you leave.

### Return to ship

In the launcher, **Return to ship buttons** chooses a local controller shortcut for RAC1.
The default is `L1+R1+L2+R2+Start`: hold all four shoulder buttons, then press Start.
The last button is the trigger; all earlier buttons must already be held. For example,
`L3+Select` holds L3 and presses Select. Use `Off` to disable the shortcut.

The shortcut returns through the current planet's ship-arrival sequence, preserving
collected rewards and inventory. It works during Ratchet gameplay, including a rail or
vehicle ride, and is disabled in menus, cutscenes, while dead, or while playing as Clank.
The trigger press is consumed until release so the default does not also pause the game.

On Novalis, the ship is available before completing its normal quest. The quest’s
randomized reward remains available separately; this grants no extra coordinates.
Until that quest is done, Agnogg's ship hides Ratchet's ship every frame; the mod shows it
again right after, so it is drawn and solid, and leaves the take-off's camera to the level.

### Starting weapons

**Starting weapons** (RAC1 only) replaces the former **Keep the starting gear** switch:
**Vanilla** is its on and **Shuffled** its off. A setting saved for the old switch is not read:
the choice starts at Vanilla.

- **Vanilla**: start with the Bomb Glove, as the game does.
- **Shuffled**: the starting location joins the shuffle, with no guaranteed weapon.
- **Non-Broken**: start with one random normal or gold weapon besides the R.Y.N.O.
- **Unrestricted**: start with any one normal or gold weapon.

With Non-Broken and Unrestricted the weapon is drawn from the seed, as the Archipelago world's
`starting_weapons` does: the start gives it, and the place that gives that weapon in the game
gives the Bomb Glove in its place (for a gold weapon, its case when gold cases are shuffled,
else its base weapon's place). Gold weapons can be drawn even when gold cases are not shuffled;
receiving one gives its base weapon and gold upgrade. The spoiler log names the weapon. Their seed
codes add an `N:` (Non-Broken) or `U:` (Unrestricted) prefix, after `R:` for a random starting
planet; Vanilla and Shuffled codes are unchanged.

### Panda291's options

The Ratchet & Clank options of Panda291's Archipelago world
([worlds/rac1](https://github.com/Panda291/Archipelago/tree/main/worlds/rac1)), which the
Archipelago mod's world has too. Each defaults to what the item randomizer did before them, and a
seed with all of them at their defaults places exactly as before. Seed codes carry them in an
`X` prefix of four characters (`R:N:G:Xxxxx:XXXX-XXXX-XXXX`), last of the prefixes; a code
without one has them all at their defaults.

- **Shuffle packs**, **Shuffle helmets**, **Shuffle boots** (on): with Shuffle gadgets, off keeps
  that group where the game has it.
- **Shuffle skill points** (off): each skill point gives a reward when the game awards it, and 30
  more gold bolts join the shuffle. Each asks for what its challenge takes (Panda291's rules), and
  may hold what you need to go on. The game still awards the skill point. The spoiler log lists
  them under their own heading.
- **Vendor logic** (No Bolt Logic): a purchase of 7,500 bolts or more (the shady salesman, the
  Visibomb Gun, the Tesla Claw, the Ultra Nanotech, the gold-weapon cases, ...) also needs the
  bolts: **Only Metal Detector**, the Metal Detector and a planet to dig on; **All Bolts**, that or
  enough planets open (Panda291's bolt counts) to add up to well over the price. The Metal
  Detector is then a reward the way on may need.
- **Progressive weapons** (Normal): with gold cases shuffled, **Progressive** puts two progressive
  rewards per weapon in place of the weapon and its gold version: the first gives the weapon, the
  second its gold version. **Vanilla**: a gold weapon is only its upgrade, until you have the
  weapon. **Normal**: a gold weapon gives its weapon too, as before.
- **Progressive packs**, **Progressive nanotech** (Vanilla): three Progressive Packs for the
  Heli-Pack, Thruster-Pack and Hydro-Pack, two Progressive Nanotech for the Premium and Ultra
  Nanotech, given in that order, the reverse, or an order the seed draws (the spoiler log says
  which).
- **Gold bolt pack size** (1): with gold bolts shuffled, each gold bolt reward gives that many.
  Only enough are placed for the cases and some more (1 and 60 gold bolts' worth, Panda291's
  count); their other places give a **bolt pack**.
- **Bolt pack size** (15,000), **Bolt multiplier** (1), **Metal Detector bolt multiplier** (1):
  a bolt pack's bolts, and how many times every bolt picked up, or dug up with the Metal Detector,
  counts. These change no placement and are not in seed codes.

A set is progressive only where every place of it is shuffled: with the packs kept where the game
has them, Progressive packs does nothing. A progressive reward gives the first of its set you do
not have yet, and its banner and model are that item's.

### Random starting planet

Set **Random starting planet** in the launcher (RAC1 only). It defaults to off.

New games skip the Veldin tutorial and depart for a seeded starting planet. Clank accompanies Ratchet; no movement gadgets are granted. The selected planet must have a non-optional reward route playable without items. A ship-side vendor may instead sell the one local item needed to open a route; generation verifies or reserves that reward. Other planets' coordinates still need to be collected. The skipped first flight grants the selected planet instead of Novalis.

Random-start seed codes use an `R:` prefix. A shared code includes this setting and reproduces both the starting planet and rewards; ordinary seed codes keep their original starts and placements. The spoiler log names the starting planet.


### Going Commando reward models

**Reward models** in the OpenRAC launcher is on by default. It changes the displayed model and
inventory icon to the actual randomized reward in Megacorp/Gadgetron vendors and at physical
Platinum Bolt, Nanotech Boost, apartment, gadget, Hypnomatic Part and wrench-upgrade pickups.
Turn it off and reload the mod to keep the original game models and icons. This is a local
presentation choice: it does not change the seed, prices, collection rules or the item awarded.
The reward text option is independent.

Normal vendor weapons use their native vendor presentation. Other displays use the saved
calibration for their context, including separate Swingshot and Grindboots apartment profiles,
paired apartment boots, and a separate ship-race profile. Upgrades retain their own meshes and
inherit the base weapon's adjustments; Mega/Ultra Heavy Lancer inherit Heavy Lancer instead.
A Platinum Bolt reward at a native Platinum Bolt keeps its original presentation.
Archipelago rewards for other players use the multicolored Platinum Bolt and the Help menu Moves icon.

These local builds require OpenRAC's model APIs (1.35 or later) and the RAC2 vendor preview/draw
hooks. The package contains only the source asset generator and fixed calibration, without model editors,
teleports, free challenges, pickup blocking or testing saves. The current calibration was tuned
on USA v1.01; PAL and USA v2.00 gameplay tests pass, but their visual placements need in-game review.


#### Prepare reward models locally

The mod does **not** distribute game meshes, textures or animation frames. Generate them once from
your own extracted RAC2 data and disc. The generator comes with the mod, in
`ui/tools/reward_models`, and needs nothing beyond the OpenRAC launcher: its install folder has
the Python (3.10 or later) and the `extractor` folder the generator uses. On Windows the launcher
is in `%LOCALAPPDATA%\OpenRAC Launcher\openrac` and your game data in `%USERPROFILE%\OpenRAC`. From
the installed mod's folder (`%USERPROFILE%\OpenRAC\active\rac2\data\plugins\item-randomizer`),
run in PowerShell:

```powershell
& "$env:LOCALAPPDATA\OpenRAC Launcher\openrac\python\python.exe" ui\tools\reward_models\generate.py --levels "$env:USERPROFILE\OpenRAC\active\rac2\data\port\ntsc" --iso "$env:USERPROFILE\OpenRAC\active\rac2\data\iso_data\rac2\disc.iso" --extractor "$env:LOCALAPPDATA\OpenRAC Launcher\openrac\extractor" --output reward-models
```

You only do this once. At its next start the mod keeps a copy of the generated models in its data
folder, which the mod's updates leave alone, and copies them back after an update. The log says
"Reward models kept in the mod's data folder for its updates." and, after an update, "Reward
models restored after the mod's update." Models generated before this version are kept too, and if
an update took them before a copy was made, they come back from the launcher's copy of the mod's
previous folder (`plugins/.previous`). Run the generator again after a mod update only if the mod
asks for it (a release with new models).

Elsewhere, or with your own Python and an OpenRAC source checkout's `extractor`:

```text
python ui/tools/reward_models/generate.py --levels "<OpenRAC>/active/rac2/data/port/ntsc" --iso "<OpenRAC>/active/rac2/data/iso_data/rac2/disc.iso" --extractor "<OpenRAC>/extractor" --output reward-models
```

Choose your own extracted region in `--levels` (`ntsc`, `pal` or `ntsc2`). The generator reads those files, assembles and
poses the reward models, and creates `reward-models` beside the mod manifest. It makes no downloads,
never edits the original level pack, and preserves the mod's fixed display calibration. Reload the
mod afterwards. When generated files are missing, the game keeps its original model and logs one
setup message. Generated assets are ignored by Git and excluded from release packages: **do not
upload or distribute the generated `reward-models` folder**.
