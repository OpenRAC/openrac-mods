# Cheats

**Ratchet & Clank and Going Commando.** Going Commando (USA v1.01, PAL and USA v2.00 Greatest
Hits) has its own part: see [Going Commando](#going-commando) below.

Cheats for Ratchet & Clank on OpenRAC's native port (PAL and NTSC-U discs), switched on and off
while you play: invincibility, infinite ammo, infinite oxygen under water and a bolt multiplier,
with buttons that refill your ammo and give you bolts.

With the mod off, or every cheat off, the game is the PlayStation 2 game.

## Playing

Install it from the launcher's **Mods** tab (**Add from a link**:
`https://github.com/OpenRAC/openrac-mods`), switch it on and play. In a level, open the pause
menu, then **Options**, then **Cheats**:

| Row | What it does |
|---|---|
| Invincibility | Off / On: hits take no health |
| Infinite ammo | Off / On: shots use no ammo; switched on, every weapon you own is filled first |
| Infinite oxygen | Off / On: Ratchet never runs out of air under water, as with the O2 Mask |
| Bolt multiplier | x1, x2, x3, x5, x10, x100: each bolt you pick up counts that many times |
| Refill ammo | Fills every weapon you own to its most |
| Give 10000 bolts | Adds 10,000 bolts |

The same switches and buttons are in OpenRAC's own menu, at any time in the game: open it
(Alt, or Start+Select on a pad, or the drawer on a touch screen) and its **Cheats** menu has
switches for *Invincibility*, *Infinite ammo* and *Infinite oxygen*, a choice for the *Bolt
multiplier* between two arrows, and the *Refill ammo* and *Give 10000 bolts* buttons. What is
switched there shows on the pause page and the other way round. The gift of bolts needs a level.

OpenRAC's menu pauses the game while it is open, so what you switch there, or press, takes effect
once you close it. Before OpenRAC's mod interface 1.19 the menu has no switches: each row's label
says *On* or *Off* and changes only once the menu is closed and opened again, and each press on
*Bolt multiplier* steps it on (x100 back to x1).

The launcher's settings say what is on at the start. A cheat switched on the page lasts until the
game closes; it is not written back to the launcher. The settings:

| Setting | Default | |
|---|---|---|
| Invincibility | off | On at the start |
| Infinite ammo | off | On at the start |
| Infinite oxygen | off | On at the start |
| Free vendor | off | On at the start (Going Commando only) |
| Bolt multiplier | x1 | The multiplier at the start |
| Weapon experience multiplier | x1 | The multiplier at the start (Going Commando only) |
| Damage multiplier | x1 | The multiplier at the start (Going Commando only) |
| Movement speed multiplier | x1 | The multiplier at the start (Going Commando only) |
| Jump height multiplier | x1 | The multiplier at the start (Going Commando only) |
| Show the cheats in the HUD | on | A small line at the bottom of the screen names the cheats that are on |
| Detailed log | off | For bug reports: a line in the game's log for each cheat switched and each refill |

Invincibility stops hits, not deaths that are not hits: a fall out of the level or a crusher
still ends Ratchet, as the game sets his health to 0 there without hitting him.

The pause menu's Options page has room for two items from all mods together (the
[multiplayer](../multiplayer/README.md) mod takes one). When two other mods have taken them, the
game's log says so, and the cheats stay as the settings say.

Cheats cannot be played in a multiplayer party (`"multiplayer": "solo"`): with it on, the
[multiplayer](../multiplayer/README.md) mod can neither host nor join; turn it off and start the
game again to play together. In a party the host's game owns the world's bolts (a member's pickup
is a claim the host pays), so a multiplier would not apply to a member's bolts the way it does
alone.

## How it works

Each cheat is applied where the game takes the value, through one of OpenRAC's hook points
([docs/port/MODS.md](https://github.com/OpenRAC/OpenRAC/blob/master/docs/port/MODS.md), section
4) where there is one; with a cheat off its hook calls the game's own function as it was called,
and nothing is written.

| Cheat | Hook point | |
|---|---|---|
| Invincibility | `rac1.player.take_damage` (Hero_TakeDamage) | A hit that would take health is not passed on |
| Infinite ammo | `rac1.weapon.take_ammo` (Weapon_TakeAmmo) | A shot that would take rounds is allowed and takes none |
| Bolt multiplier | `rac1.moby.collect_bolt` (Moby_CollectBolt) | The game counts the bolt, then the mod adds the rest of the multiple (`openrac_api.bolts`) |
| Infinite oxygen | none | After each tick the hero's air (`underwater_air`, a full breath 10000) is put back to full, so the breath the tick took never brings it to 0 |

There is no hook point on the air: each tick Ratchet swims without the O2 Mask, the game
(try_transition_hero_water_state) takes a breath off it and sends him up when it reaches 0. A
hook point there would let the mod do without writing it each tick.

The refill writes each owned weapon's ammo (`weapon_ammo_counts`) to the max of the items' table
(the one the game's ammo pickups and vendor read), so it follows the
[difficulty](../difficulty-mod/README.md) mod's max ammo. The page is a page of the game's own
menus (`ui_page`, `ui_pause_item`, interface 1.9), and the HUD's line is `hud_text_set`
(interface 1.12), shown again after each level load; the line fits that call's fixed 64-byte
buffer, cut back to the last whole cheat it names (marked with three dots, not an ellipsis: only
characters the game's HUD font draws) when more cheats are on at once than it holds, as on Going
Commando with every multiplier and toggle on together. The overlay's menu is `developer_menu`
(interface 1.10): its presses are taken at a tick's boundary (`take_developer_menu_action`). From
interface 1.19 its rows are the menu's own switches and choice (`menu_switch`, `menu_choice`),
which the menu turns over at once; the mod reads the state each was left in (`menu_value`) and sets
them again when the page changed a cheat. Before 1.19, each switch's label is set again when it
changed (`developer_menu_set_label`). A port without the menu, or another mod's menu titled Cheats,
leaves the pause page alone, with a warning in the log.

### The page and the stick

The game turns the left stick into the pad's directions once it leans past about a third of the
way (its pad reading), and the page's rows step their value on Left and Right; OpenRAC's port then
steps the row forward, and chooses a button, for any of Cross, Left and Right. So the stick pushed
down onto a row, a little off straight, would switch it. The mod reads the first pad's reports
(`on_pad`, leaving them as they are) and checks each of the page's events against what the
player does (`src/common/pad_intent.cpp`):

- the stick pushed more up or down than sideways: the cursor moving, nothing changes and the page
  shows the cheat as it is;
- Left (the d-pad, or the stick pushed more left than up or down) steps back, Right and Cross
  forward;
- a button is chosen by Cross only, or by a press the pad does not show (a mouse click, a touch).

The addresses (`src/rac1/discs.h`) are the ones the difficulty, ammo-max and item randomizer mods
already use, from the decompilation.

## Building

As every native mod here (the repository's [README](../README.md#building)). The tests:

- `cheats_cheats`: the shared part alone (the multiplier's steps, the bolts added, the HUD's line);
- `cheats_rac1_load`: the library as the port loads it, against a host table and game memory of
  the test's own, on both discs (the hooks, the page's rows and buttons, the overlay's menu with its labels before 1.19 and its switches from 1.19, the air, the HUD's
  line);
- `cheats_rac2_load`: the same, on Going Commando's three discs, and its own cheats: free vendor,
  the weapon experience, damage, movement speed and jump height multipliers, and the
  give-every-item, Mega-upgrade and unlock-every-planet buttons (each against a fake game function
  behind its hook point, or, for the weapon experience multiplier, a frame's gain on an owned
  item's raw experience read against the tick before, read but not multiplied outside a level);
  that a normal tick's own gravity, not a jump, is left alone; and the HUD line cut back, not a
  word cut in half, when more cheats are on at once than its fixed buffer holds.

## Layout

One library for every game it will support ([docs/MULTI_GAME.md](../docs/MULTI_GAME.md)):
`src/mod.cpp` hands the load to `src/rac1`, over `src/common`. Going Commando has the same
`take_damage` and `take_ammo` hook points (`rac2.player.take_damage`, `rac2.weapon.take_ammo`),
so its part is a `src/rac2` of its own.

## Going Commando

The same Cheats page and OpenRAC menu, on Going Commando's three discs (USA v1.01 `ntsc`, PAL
`pal`, USA v2.00 `ntsc2`):

| Row | What it does |
|---|---|
| Invincibility | Off / On: hits take no health (`rac2.player.take_damage`) |
| Infinite ammo | Off / On: shots take no rounds (`rac2.weapon.take_ammo`); switched on, every weapon you own is filled first |
| Free vendor | Off / On: every vendor entry (a weapon, its ammo, a Mega upgrade, armor) costs 0 bolts (`rac2.vendor.price`) |
| Bolt multiplier | x1 ... x100: each bolt coin counts that many times (`rac2.bolt.collect`) |
| Weapon experience multiplier | x1 ... x100: each point of a weapon's experience counts that many times, so it reaches its next version sooner |
| Damage multiplier | x1 ... x100: each hit you deal counts that many times (`rac2.combat.post_hit`) |
| Movement speed multiplier | x0.5 ... x5: Ratchet's ground speed counts that many times (`rac2.player.approach_speed`) |
| Jump height multiplier | x0.5 ... x5: a jump's own rise counts that many times (`rac2.player.update`) |
| Refill ammo | Fills every weapon you own to its current version's max (a Mega weapon's own max) |
| Refill health | Fills Ratchet's health to his max nanotech (not while in a vehicle, nor once he is dead) |
| Give 10000 bolts | Adds 10,000 bolts |
| Give 50 platinum bolts | Adds 50 to the platinum bolts total (`rac2.collectibles.platinum_count`); regular bolts on a port without that hook |
| Give every weapon and gadget | Gives every item (`rac2.item.give`); nothing for one already owned |
| Mega-upgrade every weapon | Moves every owned weapon's row to its last (a Mega weapon's own), its experience cleared |
| Unlock every planet | Puts every planet on the ship's map (`rac2.planet.unlock`) |

Going Commando has no oxygen to run out of, so *Infinite oxygen* is Ratchet & Clank's only (its
setting says `"games": ["rac1"]`), and no vendor, weapon experience, combat damage, movement
speed or jump of Ratchet & Clank's own to speed up or scale, so *Free vendor* and the weapon
experience, damage, movement speed and jump height multipliers are Going Commando's only (their
settings say `"games": ["rac2"]`). The addresses (src/rac2/discs.h) are the ones the difficulty
mod, ammo-max and the item randomizer already use on each disc; the experience table (`exp`), a
row's next version (`kRowNext`) and his target ground speed (`kHeroTargetSpeed`) are ones
ng-plus-plus and the difficulty mod already use, a hit's damage (`kHitDamage`) is ng-plus-plus's
offset too, and his own velocity (`kHeroVelocity`) is OpenRAC's own port source's
(`port/game/rac2/host/play.c`'s `HERO_VELOCITY`).

The weapon experience multiplier has no hook point to work from: the game adds a weapon's
experience directly, not through a call OpenRAC exposes. Each frame it reads every owned weapon's
raw experience against the tick before and, for a gain, adds the rest of the multiple, the same
way the bolt multiplier does; the game's own level-up check, which reads the same raw value, then
steps the weapon up sooner. Outside a level (the pause menu, a vendor) the value is only read, not
written, so a change there is never read back as a level's gain and multiplied once a level is
back.

The damage multiplier scales up a hit's request (`Moby_PostHit`'s, its damage at a fixed offset)
before the game takes it, then puts the original value back: the same request may be posted to
another victim once this call returns, and a request left scaled would be scaled again there.

The movement speed multiplier scales up his target ground speed (`Hero_ApproachSpeed`'s own
comment names it, freshly set from the stick each tick before this hook is called, so there is no
"put back" to do: the game sets its own fresh, unscaled value again next tick regardless of what
this mod leaves it at) and the easing rates (`up` and `down`) the same way, so reaching the new
speed takes as long relatively as it always does. Its own, smaller steps (x0.5 to x5, half speed
included) rather than the other multipliers' x1 to x100: too fast breaks control, where more of a
bolt, experience point or hit is only ever a bigger cheat.

The jump height multiplier has no jump hook point to work from either: a jump is told from a
tick's own gravity by how much more it raises his own vertical velocity (`kHeroVelocity`) in one
tick than gravity alone ever does (a threshold comfortably past any one tick's own gravity change
and comfortably under any real jump's own rise). Only that rise is scaled, in case he was already
moving some other way (a spring, a gust), not his whole new velocity; gravity still pulls him back
down afterward at its own rate, unscaled, so the whole arc is higher, not faster to fall. The same
smaller steps as the movement speed multiplier, for the same reason.

Give every weapon and gadget, and unlock every planet, take no cheat of their own: each is taken
transparently (`mod.hook`, never changing what the hook point does) only so the button can call
the game's own giver or unlocker directly, the way `openrac::Mod::original` is meant to be used.
Mega-upgrade every weapon takes no hook point at all: it moves each owned weapon's row the weapon
table's own way (`discs.h`'s `kRowNext`, followed to the last row, however many steps that takes),
as the vendor's own Mega purchase (`rac2.item.upgrade`) does, without going through the vendor.

Going Commando has no platinum bolts save field of its own (that is a later game's currency); the
button adds to whatever `PlatinumBolts_CountTotal` already reports (0 on an unmodified save), a
newer hook point than the others here, so a port without it gives regular bolts instead, the same
way the bolts gift does.
