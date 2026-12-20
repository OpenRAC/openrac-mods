# Archipelago

Plays Ratchet & Clank, on OpenRAC's native port (PAL and NTSC-U discs), in an
[Archipelago](https://archipelago.gg/) multiworld. The gadgets, weapons, vendor slots, gold bolts
and infobots are locations. Each one may hold an item of any player, in any game. What the others
find for you comes to you as you play. Beat Drek to finish your part.

With the mod off, the game is the PlayStation 2 game.

Archipelago can't be played in a multiplayer party: its checks and items belong to one slot, and a
party shares its items. With it on, the Multiplayer pages say so: turn it off to host or join.

## Playing

1. Whoever makes the room installs `rac1.apworld` from
   [Panda291's releases](https://github.com/Panda291/Archipelago/releases) (double-click it, or put
   it in Archipelago's `custom_worlds` folder; the Linux AppImage reads
   `~/.local/share/Archipelago/worlds`), and generates with your player YAML
   (game `Ratchet and Clank`).
2. Install the mod from the launcher's **Mods** tab (**Add from a link**:
   `https://github.com/OpenRAC/openrac-mods`), switch it on and fill in its settings.
3. Start a **new game**. A line at the top of the screen says when the mod is connected, and what
   is found and received.
4. Optional: a tracker. SomeLazyGamer's
   [RaC AP PopTracker pack](https://github.com/SomeLazyGamer/RaC-AP-Poptracker/releases) tracks
   Panda291's world (made for its APWorld 0.3.0) and can follow the room on its own. Put the
   release in [PopTracker](https://github.com/black-sliver/PopTracker/releases)'s `packs` folder
   (`Documents/PopTracker/packs`, zipped or not), open it and connect it to the same room and slot.

| Setting | Default | |
|---|---|---|
| Server | `archipelago.gg:38281` | The room's address. `host:port` tries `wss://` first, then `ws://`. Write `ws://` or `wss://` to use only that one |
| Slot name | your launcher name | The `name` in your player YAML |
| Password | blank | The room's password |
| Spoiler folder | blank | Archipelago's output folder, where the page looks for the room's spoiler log; blank: `C:\ProgramData\Archipelago\output` |

**The mod's page** (**Mods > Archipelago > Open** in the launcher) has three tabs. **Received** lists
every item the server has sent your slot, the newest first, with who sent it and where it was
found. **Locations** shows what each of your locations holds and for whom, as the server told the
game when it connected, covered until you ask to see it, with a tick by each one checked. The
client keeps the page's store up to date while connected (`received.json` in
`mod-tools/archipelago`, beside the mod's data folder); the last copy stays after the game closes.
**Playthrough** shows the room's playthrough from its spoiler log, step by step, ticking your
checked locations, also covered until you ask. When the game connects, the mod looks for
`AP_<room>/AP_<room>_Spoiler.txt` in Archipelago's output folder (the Spoiler folder setting), where
the Archipelago host leaves a room it serves. For a room hosted elsewhere, **Load a spoiler file**
takes the spoiler log from the room's page. The server itself never sends one.

### Panda291's world

[Panda291's RAC1 world](https://github.com/Panda291/Archipelago/releases) (game `Ratchet and
Clank`, from v0.3.2) is the one to play: the PS3 client (bordplate's Lawrence) plays it too. This
repository's own `rac1.apworld` (game `Ratchet & Clank`) still works, and the YAML options below
are its. When the room has Panda291's game and not this repository's, the mod connects as theirs;
in a room with both, it tries this repository's first and theirs when the server says the slot is
not that game's.

Their world's ids are turned into this mod's as they come and go (`src/panda_world.hpp`): their 134
locations are the mod's own checks, the gold bolts and skill points numbered as Lawrence numbers
them. Their YAML's options come through as the game sees them: the starting weapon and planet
(starting items there), the bolt and gold bolt packs, the bolt multipliers and the progressive
items. Not done:

- their skill point items (`Take Aim: Skill Point` ...) give nothing in the game;
- death link: their world sends no death link option, and the mod has none.

## The YAML's options

| Option | Default | |
|---|---|---|
| `vendor_logic` | `all_bolts` | The logic is [Panda291's RAC1 world](https://github.com/Panda291/Archipelago/tree/main/worlds/rac1)'s, for every place. A purchase of 7,500 bolts or more also needs the bolts. **all_bolts**: the Metal Detector and somewhere to dig with it, or the planets reached hold enough bolts (Panda291's table: 36,500 in all for a 7,500 purchase, up to 560,000 for the R.Y.N.O.). **only_metal_detector**: the Metal Detector and somewhere to dig. **no_bolt_logic**: the price is ignored |
| `shuffle_items` | off | All nine entries in the Items category; off keeps them vanilla, independently of gadgets. Requires OpenRAC interface 1.16+ |
| `shuffle_gadgets`, `shuffle_packs`, `shuffle_helmets`, `shuffle_boots`, `shuffle_weapons`, `shuffle_vendor`, `shuffle_gold_bolts`, `shuffle_infobots` | on | Off: that pool keeps the game's own items in place. Packs: Heli-, Thruster- and Hydro-Pack; helmets: Sonic Summoner, Pilot's Helmet, O2 Mask; boots: Grindboots, Magneboots; gadgets: the rest |
| `gold_bolt_progression` | on | With `shuffle_gold_bolts`: a gold bolt may hold progression, only where its own requirements are met. Off: gold bolts never hold progression |
| `shuffle_skill_points` | off | On: the 30 skill points are locations too, with 30 more gold bolts among the items. Each asks for what its challenge takes, and may hold progression. Named by planet and number, in the game's flag order |
| `shuffle_gold_weapons` | off | Add the ten gold-weapon case purchases as locations, with the ten gold weapons among the items. Cases keep their retail bolt prices and cost four gold bolts each. Receiving a gold weapon gives its base weapon and gold upgrade; it never spends currency or buys the original case |
| `start_in_new_game_plus` | off | Enable the game's New Game+ (challenge mode) after connecting and validating the save. Uses fresh Archipelago inventory and the selected starting weapon; does not import completed-save items or checks. False leaves an already earned New Game+ save as it is |
| `starting_weapons` | `vanilla` | **vanilla**: start with Bomb Glove. **shuffled**: shuffle the starting location, with no guaranteed weapon. **non_broken**: start with one random normal or gold weapon except the R.Y.N.O. **unrestricted**: start with any one normal or gold weapon. **random_item**: any weapon but the Drone Device, any gold weapon, or, with `shuffle_gadgets`, a gadget. This option controls the starting location independently of `shuffle_weapons`; a random start exchanges slots with Bomb Glove before shuffling, including when its pool is off |
| `pack_size_gold_bolts` | 8 | Each gold bolt item gives this many gold bolts (1 to 40): fewer gold bolt items, and bolt packs in the rest of their places. 1 when `shuffle_gold_bolts` is off |
| `pack_size_bolts` | 15000 | The bolts a bolt pack (the filler item) gives, once per game: the save keeps how many it has been paid. Needs OpenRAC interface 1.16+ |
| `enable_bolt_multiplier` | 5 | Each bolt picked up counts this many times (1: as the game). Needs the `Moby_CollectBolt` hook |
| `metal_bolt_multiplier` | 35 | A bolt the Metal Detector digs up counts this many times instead |
| `progressive_weapons` | `normal` | With `shuffle_gold_weapons`. **normal**: a gold weapon also gives its weapon. **vanilla**: a gold weapon waits for its weapon. **progressive**: one Progressive item per weapon, twice: the weapon, then its gold version |
| `progressive_packs` | `vanilla` | Three Progressive Packs instead of the packs, giving Heli-, Thruster- then Hydro-Pack (`progressive`), the reverse (`progressive_reversed`) or a seeded order (`progressive_random`) |
| `progressive_nanotech` | `vanilla` | Two Progressive Nanotech instead of the Premium and Ultra Nanotech, in the same three orders |

For a weighted choice, put this under `Ratchet & Clank:` in your player YAML:

```yaml
  starting_weapons:
    vanilla: 50
    shuffled: 0
    non_broken: 0
    unrestricted: 0
```

`starting_weapons` replaces `keep_starting_gear`: use `vanilla` for the former on behavior,
or `shuffled` for the former off behavior with weapons shuffled. Old YAML files must be
updated: `keep_starting_gear` is no longer recognized. Replace `keep_starting_gear: true` with
`starting_weapons: vanilla`, or `keep_starting_gear: false` with `starting_weapons: shuffled`.

These are relative weights: this example always selects vanilla. Set `non_broken: 50` and
`vanilla: 0` to always start with a random weapon other than the R.Y.N.O. The weapon is chosen
when the seed is generated. Install an APWorld containing this option before generating.

To start in New Game+ with a random non-R.Y.N.O. weapon:

```yaml
  start_in_new_game_plus: true
  starting_weapons: non_broken
```

This needs both an APWorld and a native mod containing the New Game+ option. Generate a new seed,
connect to its server, and start a new game. The mod enables challenge mode once the server has
sent the option and accepted the save; it does not run the completed-save restart or grant its inventory.

To shuffle the gold-weapon cases and allow a random normal or gold starting weapon:

```yaml
  shuffle_gold_weapons: true
  start_in_new_game_plus: true
  starting_weapons: non_broken
```

Each gold weapon is one location shared across its appearances in both shops. Purchase checks
are saved separately from owned upgrades, including across a completed-save New Game+ restart.
Gold bolts become progression currency for this option; the game still spends only four per
purchase, and the balance is capped at the retail total of 40. The logic conservatively expects
all 40 before relying on these purchases so their order cannot exhaust currency. The player's
own gold-bolt currency is never placed in these cases. Other rewards follow the normal
expensive-purchase progression restrictions. Without a New Game+ start, the logic treats the
full case selection as postgame; with it, full Novalis shop access is enabled without granting
any upgrades or marking any cases bought. Cases retain their retail models and dialogue; a nearby-case preview names the actual scouted
reward, recipient, bolt price and four-gold-bolt cost before purchase. Archipelago delivers the
shuffled reward when the purchase is checked.

Random starting-weapon modes include all ten gold variants even with gold-case shuffle off.
With gold cases off, a gold starter replaces its base weapon's item and moves Bomb Glove to that
base weapon's original slot. With gold cases on, it exchanges rewards with its own case.

Randomized gold-case purchases need an OpenRAC build containing
[OpenRAC/OpenRAC#444](https://github.com/OpenRAC/OpenRAC/pull/444), which adds the independent
unspent-gold-bolt hook, `GoldBolts_CountUnspent`. SDK 1.14.6 does not provide this hook;
a host built from that release cannot enable randomized gold-case purchases. Other mod options
still load; gold-case purchases are blocked with an update notice rather than charging the
wrong currency. Update the OpenRAC host to a build containing #444 to use gold-case shuffle.

`shuffle_infobots` includes the 13 NPC coordinate rewards, such as the Novalis
Plumber and Batalia deserter and commando, in the item pool. Turn it off to keep
those rewards vanilla. The first Veldin-to-Novalis flight stays fixed. Generate a
new seed with the updated APWorld to use these checks; older seeds retain their
original NPC rewards. NPC purchase prompts retain the game's original text.

## How it works

- The locations are the [item randomizer](../item-randomizer/README.md)'s table, and so are the
  hooks. The mod uses that mod's sources: they share one table.
- At a location, the game gives nothing. The server is told, and sends back what is there when it
  is yours.
- The game's own save keeps which locations you have had, and every item is one you keep. So the
  mod keeps no file of its own. At each level start it tells the server every location you have
  had, and each tick it gives you what the server sent and you lack.
- A save from another seed is caught, and its checks are not sent (a line says so). Each save
  names its own room (the seed and your slot name), in the mod's data the port keeps beside it
  (mod interface 1.16), so a save copied to another computer, imported, or moved to another slot
  is still known. For a save without that (made with an older version of this mod, or an older OpenRAC), the mod
  falls back to which room's game each memory card slot held on this computer, in its own folder
  (`save-slots.tsv`; interface 1.11); and for a slot it has not seen either, it guesses from the
  checks: a save with checks the server never saw from your slot that lacks some it saw.
- Items arrive only while you are in control in a level, not in a cutscene or a menu.
- Until Bomb Glove is owned, the game's starting equipment and Circle/Triangle shortcuts cannot
  bring it out. Stale Bomb Glove selections switch back to the wrench; other weapons and a Bomb
  Glove awarded by the server keep their normal behavior.
- The goal is sent when Drek's ending scene starts on Veldin.
- The connection runs on a thread of its own and comes back by itself when it drops. `wss://`
  uses mbedTLS and the system's root certificates. The server's messages may come compressed
  (permessage-deflate, inflated with miniz).

## Building

From the repository's root, with the SDK as in the [main README](../README.md):

```
cmake -S . -B build -G Ninja && cmake --build build
ctest --test-dir build -R archipelago
```

`build/apworld/rac1.apworld` is the APWorld: the `apworld/rac1` folder, zipped.

`apworld/rac1/data.py` holds the locations, items and rules. It is written by `tools/dump_table.c`
from the item randomizer's table, and committed so the logic can be read. Do not edit it. After a
change to `item-randomizer/src/logic.c`, write it again; the `archipelago_data` test fails until
you do:

```
cmake --build build --target archipelago_data
```

To test the world in an Archipelago checkout: put `rac1.apworld` in its `worlds/` and run
`AP_TEST_WORLDS=rac1 python -m pytest test/general` (Archipelago's own checks, on the zip), then
copy `apworld/rac1` to `worlds/rac1` instead and run `python -m pytest worlds/rac1`.

Starting a new game over an occupied save slot replaces that slot's seed association only after the save succeeds. Cancelling or failing the overwrite keeps the old association. Loading a save from another seed still blocks its checks; saving that loaded game does not change its seed association.

## Ammo drops

Crates keep the game's assigned first-break ammo. When the game rolls a new ammo
type, its candidate stock contains every owned weapon that supports ammunition,
including weapons received before their normal planet. The original selector
still prioritizes weapons below maximum ammo and falls back to the Bomb Glove
when there are no owned candidates. The real vendor stock is restored afterward.

A planet's new vendor weapon is for sale as soon as its coordinates are received,
at whichever vendor Ratchet is at: receiving Kerwan's coordinates on Aridia puts
the Blaster in Aridia's vendor, without travelling to Kerwan. Landing there later
does not list it twice.

Shuffled gold cases can be purchased without the original base weapon. Enabling
`shuffle_gold_weapons` opens the Novalis shop teleporter without requiring New Game+.
Both currency costs still apply; no upgrades or completed-save inventory are granted.

## Randomized reward presentation

Bolt Packs use a crate labeled **BOLT** above **PACK** on every face and the ordinary bolt
vendor icon. Other-game rewards have independent rainbow Gold Bolt framing, so their saved
adjustments do not affect native Gold Bolts. The crate, rainbow colouring and saved profiles
require [OpenRAC engine PR #1377](https://git.openrac.dev/OpenRAC/OpenRAC/pulls/1377).
The source classes, lettering, palette and frames are defined in the mods through the general
SDK `moby_visual_register` call. Build with an SDK containing that call (for a local dependency
build, `-DOPENRAC_SDK=<OpenRAC checkout>/sdk`). Older SDK builds and older hosts keep native
fallback models and never read the new table slot. The released SDK pin can advance once the
engine change has been released.


With OpenRAC's reward-presentation API (interface **1.22**), scouted
rewards replace the models shown by Gadgetron vendors, world Gold Bolts, equipment pickups,
Infobot pickups and shuffled gold-weapon cases. Vendor names and icons match the reward;
items from another game use a rainbow Gold Bolt with the item and recipient names. Ammunition retains
its original weapon name, icon and price. NPC prompts name the randomized reward (see
[NPC reward interaction text](#npc-reward-interaction-text)), while NPC handoff models, inventory models and original NPC scenes remain unchanged.

Approved model placement, orientation, size and spin settings are built in separately for
vendor displays, equipment/Gold Bolt pickups, Infobot pickups and gold cases. Original vendor
weapons retain their native presentation. Original Gold Bolts retain their native pickup
appearance; Gold Bolts replacing equipment use native Gold Bolt scale and motion.

Collection presents the actual reward: Gold Bolt pickup, a weapon's Gadgetron acquisition
demo, or portable Infobot opening, its coordinates video and closing without flying away.
Unsupported items collect immediately. The portable Infobot sequence is used for pickups
and purchases, not NPC handoffs. Leaving a vendor plays only the last purchased reward's
sequence. Case reward sequences run at the room center and then restore the purchase
position and facing. None of these presentations grant an extra item.

Older hosts keep the existing randomizer behavior without the optional presentation API.
A build against the pinned released SDK remains supported by the extension layout in
`src/ap_visual_api.h`. To build against the companion engine checkout instead, pass
`-DOPENRAC_SDK=<engine checkout>/sdk`. No model editor, adjustment files, preview catalogs,
teleport tools or screenshot tooling are included.

Gold-case purchase prompts name the randomized reward and retain its bolt price plus
four Gold Bolts, including the retail formatted-price dialogue path.

Each prompt has one owner. An NPC interaction prompt is named by the NPC reward text
below, with its collected and scouting rules; the reward presentation names gold-case
prompts, the vendor's item details and the purchase offers inside an NPC dialog that
has opened. The dialog and text hooks are taken once and shared by both.

The release manifest lists hooks supported by the pinned SDK. Newer optional host hooks
are probed at runtime: `rac1.vendor.draw_icons`, `rac1.vendor.draw_details`,
`rac1.ui.icon_frame`, `rac1.ui.sprite.draw`, `rac1.npc.try_dialog`,
`rac1.pickup.start_scene`, `rac1.gold_case.start_demo`. The reward-presentation engine
includes the approved Zoomerator, Raritanium, Codebot, Premium Nanotech and Ultra Nanotech
profiles for vendors, world pickups, Infobot pickups and gold cases. Same-game special
rewards use their native Items-menu icons. These display profiles do not add special
items to the shuffle pools. Drek's Fleet's CodeBot pickup shows the model of its scouted
reward until it is collected.

### Saves during NPC rewards

An NPC may autosave while the mod shows it a location's collection state instead of the
item's ownership. Save preparation, autosaves and serialization use the real inventory;
nested save calls keep that inventory until the outer save returns. The NPC then sees
its collection state again. This prevents an original gadget being saved alongside a
randomized reward; it does not repair a save already carrying that gadget.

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

### Items-menu rewards

The APWorld's `shuffle_items` option includes Hoverboard, Persuader, Bolt Grabber,
Map-o-Matic, Platinum Zoomerator, Raritanium, CodeBot, Premium Nanotech and Ultra
Nanotech. The first, third and fourth are now controlled by this option instead
of Shuffle gadgets. With the option disabled all nine stay vanilla.

The five special flags have stable item IDs in `AP_BASE + 0x400`; the six newly
shuffleable checks use `LOC_SPECIAL` locations. Real ownership and source collection
are separate, including autosaves nested inside NPC updates. ReceivedItems replay
preserves spent Raritanium; Ultra before Premium stays at eight maximum health.
The two Nanotech checks retain their original prices and purchase order.

Use a newly generated room and the matching APWorld. The new option requires an
OpenRAC host with interface 1.16 save data; keep each save's `.moddata` sidecar.
Older rooms without the option default off.

### Reward display options

**Reward models** (`reward_models`) and **Reward text** (`reward_text`) both
default to on and can be selected independently. Models controls randomized
pickup/vendor models, inventory icons and receiving animations. Text controls
randomized NPC prompts and vendor item names. Turning either off restores its
original game presentation. Reload the mod after changing these local display
preferences; they do not change the seed, item pool, prices or rewards.

### Release publishing

A maintainer publishes a version with a manual Crow run on `master` with
`RELEASE=archipelago` (`.crow/README.md`): `archipelago-v<version>` with the mod archives,
checksums and `rac1.apworld`. The launcher index is then refreshed. Pull requests do not
publish releases.

### Notification duration

Client messages, New Game+ confirmations and compatibility warnings clear after
three seconds (150 PAL or 180 NTSC ticks). The unsupported Shuffle items warning
is shown once per unsupported state instead of refreshing every tick. Gold-case
hints retain their existing short display time.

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

### Random starting planet

Set `random_starting_planet: true` in your Archipelago YAML before generating a new world. It defaults to false; there is no launcher override.

New games skip the Veldin tutorial and depart for a seeded starting planet. Clank accompanies Ratchet; no movement gadgets are granted. The selected planet must have a non-optional reward route playable without items. A ship-side vendor may instead sell the one local item needed to open a route; generation verifies or reserves that reward. Other planets' coordinates still need to be collected. The skipped first flight grants the selected planet instead of Novalis.

The generated slot data fixes the starting planet for reconnects. Vendor-assisted starts reserve the required item locally before multiworld fill. The starting weapon check remains available without replaying the tutorial.
