# NG++ changes

What changed in each version, newest first. The rules as they are now are in [details.md](details.md).

## 0.6.24

- **A ship weapon tier bought at the Ship Shack stays after a save is loaded.** The tier was booked
  with the save in `tiers.txt`, but a save loaded cuts each item byte to what that item can reach,
  and the ship's byte (the Charge Boots', which have no tiers) was cut to none: after the game was
  started again and the save loaded, the ship was back to the game's own weapons and Alpha was on
  sale again. The ship's byte now keeps all eight tiers, as the armour's does. A tier already lost
  this way does not come back: the load also booked the cut tier in `tiers.txt`. Buy it again, or
  set it with the launcher's save editor (**Ship weapons tier**).

- **The Clank Zapper, the Walloper and the Black Sheepinator earn their XP.** The game gives a
  kill's XP to the weapon it names in the enemy's health record, and it names the wrong one for
  these three at the versions NG++ levels on, which the game itself never needed XP for: the
  Clank Shocker's beam matches only the Clank Zapper's first version, so its kills went to another
  item; the Walloper's punches earned nothing; and the Black Sheepinator's dark sheep never name the
  Sheepinator (the white sheep do), so a turned enemy's XP went to whichever weapon hit it last.
  NG++ now names the Clank Zapper or the Walloper when its hit was the enemy's last (within about
  two seconds, as the game remembers an attacker), and the Sheepinator when a dark sheep takes the
  enemy's place, just before the game's award, which then gives the usual amount. The Zodiac's
  and the perks' own credit still win over it, and another weapon's later hit keeps its kill.

- **The health ring no longer disappears with Omega weapons.** Every two weapons at Omega give
  Ratchet one more health step, but a save that already had the game's full 80 went to 81 and more,
  and the game's HUD lays out its health ring for 1 to 80 steps only: past 80 it drew nothing, so
  the health panel at the top stayed empty (reported after a second weapon reached Omega). The
  steps now stop at 80: they fill what the nanotech levels and boosts have not given yet, and a
  save at 80 keeps 80 and its ring. Same on the three discs.

## 0.6.23

- **The Ice Gun is a stream of liquid nitrogen, not meteors.** Up Your Arsenal's Lava Gun is a
  stream at every version, and its V5 (the Liquid Nitrogen Gun) turns it from a lava stream into a
  blue one that freezes what it hits. NG++ now draws that. The meteors the game fires are no longer
  drawn: each flies as a ribbon of added light through its last points (a white core in a bright
  band in a wide glow, in the tier's ice colour, thinner and dimmer as it ages) with a glow at its
  head, so a held trigger is one continuous blue stream. Where it lands, a cold glow lies on the
  ground for a second (the lava pool's place) and cold puffs are thrown up. An enemy it freezes is
  set in a block of ice: a crystal that fades in over half a second to about half its opacity, with
  cold puffs rising from the enemy as it begins; when the freeze ends, or the enemy dies in it, the
  block shatters into shards that fly out, tumble, fall and fade. The game's meteor still does the
  hitting (its damage, its blast, the tiers' freeze and shatter are as in 0.6.21); only how it
  looks changes. All of it is drawn with the mod SDK's props (OpenRAC with mod interface 1.12 or
  newer; no new OpenRAC is needed) and made procedurally by `tools/make_ice_meshes.py`: nothing is
  copied from any game's files. What Up Your Arsenal does, from its code, is in
  `docs/rac3-liquid-nitrogen-gun.md`. The game's own trails and sparks of the meteor stay, in the
  tier's blue with interface 1.39. Needs no new Going Commando build: the files are in the package's
  `assets` folder.

## 0.6.21

- **The Ice Gun is ice.** Its tiers didn't act at all: the Meteor Gun's shot is a meteor of its
  own (class 2862) that the mod didn't know as the Lava Gun's, so its hits never froze or slowed
  anything, and its tier's colour was the pale frost of the icon, which left the meteors orange.
  Now every tier freezes, as Up Your Arsenal's Liquid Nitrogen Gun does: a hit freezes the enemy
  solid (it stops moving, attacking and animating, painted in ice with a bright rim), then it is
  slowed for a moment; one killed while frozen or chilled shatters into shards that hurt the
  enemies around it. Alpha freezes for two thirds of a second, Gamma longer, Epsilon a second and
  Omega two (the table is under "The Ice Gun"). With OpenRAC's mod interface 1.39 the gun is
  repainted in pale ice with its glowing lava parts in deep blue, its meteors become shards of ice
  in the tier's blue and their trails, sparks and the fire they leave on enemies come out blue;
  with an older OpenRAC the shots and their effects glow in a clear ice blue (no longer grey).
- **The Bouncer's bomblets fly faster each tier**: 7.5% a tier, 1.6 times the game's speed at
  Omega. They fly the same arc (their fall grows with them), so they still land where the game
  aimed them, and at the top they move less in a tick than their own hit radius, so they never
  skip over an enemy.

## 0.6.19

- **Only Alpha and up change how a weapon looks.** Heavy, Mega and Ultra (the Zodiac's and the
  RYNO II's) no longer tint the icon or name, recolor the shots, add a glow, change the vendor's
  version colour or touch the weapon's mobys: they look completely stock. Their damage and ammo
  are unchanged.

## 0.6.18

- **The Zodiac and the RYNO II share one path, XP and purchase in turn all the way.** Heavy (XP),
  Mega (bought), Ultra (XP), Alpha (bought), Beta (XP), Gamma (bought), Delta (XP), Epsilon
  (bought), Zeta (XP), Eta (bought), Omega (XP) and, last, **Ultima** (bought): twelve steps. The
  Zodiac's Alpha is now bought instead of earned (0.6.17 had it by XP) and it gains Ultima Zodiac
  (x8.50 damage, +36 max ammo, black and red). The RYNO II gains Mega RYNO II and Ultra RYNO II
  after Heavy, its Alpha is bought as before, and its Ultima is bought after Omega instead of
  earned. Both cost the same: Mega 6,000,000, Alpha 8,000,000, Gamma 10,000,000, Epsilon
  16,000,000, Eta 25,000,000 and Ultima 40,000,000 (see the tables under "Tiers").
- **Saves keep their tiers.** The Zodiac's numbering is unchanged: a Zodiac at Ultra stays Ultra,
  with Alpha now for sale. The RYNO II's Alpha to Ultima move up two places to make room, so each
  keeps its name; Heavy stays. `tiers.txt` is moved over once when the mod loads (the old file kept
  as that day's backup next to it), and its first line is now `ngpp-tiers 4`. The launcher's save
  editor reads layouts 1 to 4, shows the Zodiac and the RYNO II as None, Heavy, Mega, Ultra, Alpha
  to Omega, Ultima, and writes layout 4.

## 0.6.17

- **No more half-dead enemies from the Zodiac's reach.** The reach beyond the gun's own pulse now
  takes only what the gun itself could: never an enemy whose update has not run yet (far up
  Siberius's cart track, a rider killed before it started came back alive with its body hidden and
  only its claws drawn), and an enemy whose death the gun leaves to its owner only when the game
  runs that owner, so the death always follows. Such enemies far off are simply left for when they
  come near.

## 0.6.16

- **Richer bolts, everywhere.** Every bolt reward pays half as much again on top of the run
  scale: enemy drops (x2.25, x3.75, x6, x9 from the second challenge mode on, generous half as much
  again; the cap on a drop's scale is x18), arena and race prizes, space mission pay, and
  Tabora's crystal and Grelbin's moonstone trades. Platinum and obsidian shares are as before, so
  their proportions of a drop are the same. Sellers' prices and the tiers' prices are unchanged (see
  "Bigger drops" and "Prizes and prices").
- **More enemies.** The extra copies come one at the second challenge mode, two at the third
  and three from the fourth (Barlow's hounds stay at two); see "More enemies each new game".
- **Busier space missions.** Extra waves: 1 at the second challenge mode, 2 at the third, 3 at the
  fourth and 4 from the sixth; elite ships from 25% (up to 70%, Elite guard up to 90%); Feltzin's
  targets keep their pace.

## 0.6.15

- **The Zodiac costs an arm and a leg, as the RYNO II does.** Its bought steps now use the RYNO II's
  absolute prices, whatever the Zodiac's own price in the game's table is (0.6.13 and 0.6.14 only
  multiplied that price, which could come out cheap): Mega Zodiac 6,000,000, Gamma 10,000,000,
  Epsilon 16,000,000 and Eta 25,000,000 (the RYNO II's 1,000,000 times 6, 10, 16 and 25; a higher
  table price raises them). The Zodiac's own first purchase is left to the game.

## 0.6.14

- **The Zodiac follows the other weapons' shape.** Its path is now Heavy Zodiac (by XP, the RYNO
  II Heavy's 37,500), Mega Zodiac (bought, the RYNO II's first price: 6,000,000 on a 1,000,000
  price), Ultra Zodiac (by XP, 50,000), then Alpha to Omega as before (see the table under
  "Tiers"). The names come from the game's own text, so every language works; each new step has
  its own damage and max ammo (+1, +2, +3 rounds, then +4 a tier from Alpha, as 0.6.10). Heavy,
  Mega and Ultra have no color (0.6.19): only Alpha and up change how a weapon looks.
- **Saves keep their Zodiac.** A Zodiac already at Alpha or above stays at the same tier; one at
  the base weapon keeps its XP, which now counts toward Heavy. `tiers.txt` is moved over once when
  the mod loads (the old file kept as that day's backup next to it), and its first line is now
  `ngpp-tiers 3`.

## 0.6.13

- **Every Zodiac kill earns it XP again.** The reach's kills were marked a tick ahead of the clock
  that read the marks, so nearly all of them (and the pulse's kills of enemies that had just come
  out) kept whatever weapon hit the enemy before, or none. Now the pulse's vaporized kills and the
  ones its owner's explosion finishes, and the reach's vaporized, owner and drained kills all name
  the Zodiac before the game's award reads it. An enemy the reach drains keeps the Zodiac's credit
  until its own death, unless another weapon hits it meanwhile; that weapon then gets the kill.
- **The Zodiac levels as slowly as the RYNO II.** It is an overpowered weapon, so each of its XP
  steps now needs what the RYNO II's step at the same place needs (Alpha 37,500 XP up to Omega
  150,000), and its bought tiers cost the RYNO II's prices for the same tiers (see the table under
  "Tiers").

## 0.6.12

The Zodiac keeps vaporizing enemies and earning XP after a big fight. Its reach (the enemies the
game's own pulse leaves out) used to hit them with a copy of the last hit any other weapon landed,
so they died their own death, a plain explosion, often after the Zodiac's credit had run out,
and a large group sent more of those hits at once than the game's queue of 64 holds. Now the reach
takes them the way the pulse itself does: an enemy at 100 health or less (or drained to nothing)
is vaporized in the pulse's sparks and its kill recorded for the Zodiac on the spot, a part or a
squad member is left to its owner as the game leaves it, and the rest lose the pulse's drain. An
enemy the pulse itself drains to nothing keeps the Zodiac's credit until its death animation ends.
Once a minute the log has a line saying what the Zodiac did: its pulses, its kills by how they
died, how many were credited to it, the XP it gained and where its next step stands.

## 0.6.11

Zodiac experience no longer stops at the higher tiers. The fields, blasts and chains NG++ posts
for a weapon after the shot is gone were credited to whatever weapon was in hand when the enemy
died, so a kill from the Zodiac's Omega fields (and from the decoy's, sheep's, shield's, Visibomb's,
Gravity Bomb's, Lava Gun's and Tesla Claw's perk hits) earned nothing for the weapon that caused it.
Now every such hit marks its victim with its own weapon, and the kill is credited to it.

## 0.6.10

The Zodiac's max ammo grows by exactly 4 rounds with each tier (Alpha +4, Beta +8, up to Omega +32)
and is filled to the new most on each level-up, as the other weapons' is.

## 0.6.9

When a RYNO II rocket splits, the homing split rockets fly at the parent rocket's target if it had
a live one in sight, so a single shot focuses all its damage on one enemy. With no such target
(or once it dies) they pick their own as before.

## 0.6.8

The Shield Charger and Tesla Barrier last longer, take more arcs before they collapse and hit
harder with each tier (see "Weapon tuning", Shield Charger and Tesla Barrier).

## 0.6.7

The Bomb Glove, Visibomb Gun, Tesla Claw, Walloper and Zodiac reach Alpha by XP: a full bar (6,000
XP) levels them up instead of leaving the bar full with nothing to buy.

## 0.6.6

The armor tier's paint is only on Ratchet in normal play while he wears Carbonox and owns a tier:
in cutscenes, and without Carbonox, he looks as in the stock game. The armor vendor's preview keeps
its paint.

## 0.6.4

- **The Zodiac earns XP from its kills.** The game gives a kill's experience to the weapon named
  in the dead enemy's health record, which a landed hit sets. The Zodiac's pulse posts no hit, and
  NG++'s reach (0.6.1) posts a copy of an earlier weapon's hit, so the Zodiac's kills went to
  another weapon or to none, and its Alpha tier ("on sale after 6,000 more XP") never unlocked.
  Now an enemy killed by the pulse, its drain or the reach names the Zodiac as its death is
  recorded, and the game's own award gives the Zodiac the usual experience (times the new game's
  and an elite's multiplier), once. Other weapons' kills are unchanged.

## 0.6.3

- **Tiers survive sessions the mod missed.** When the mod did not load for a while, the saves'
  clocks advanced without NG++ recording them, and the next load found "a save never seen" and
  showed no tiers. Now a loaded save whose clock the book does not have (and that shows weapon
  experience, so it is no new game) takes the levels of the book's closest earlier record, which
  is recorded under the new clock; the log names both clocks. Records with a later clock are
  never taken, and no entry is dropped or overwritten.
- Before tiers.txt is rewritten, one dated backup a day is kept next to it (tiers-YYYYMMDD.txt),
  the last 7.

## 0.6.2

- Built against the mod SDK 1.34.0 and declared for mod interface 1.34: it loads only on an
  OpenRAC with that interface or later, as the armor vendor's tiers need.

## 0.6.1

- **RYNO II rockets no longer hover.** A homing rocket only turned by its target's own motion, so
  near a target that stood still or shuffled in place it went back and forth over it like a
  firefly, and it chose enemies the game still held hidden at their spawn points (Grelbin's Yetis
  waiting to come out, enemies asleep far off, dying ones). Now each homing rocket flies at full
  speed and NG++ steers it: it only takes live, shown enemies the game is running, in sight (no
  wall between); it turns harder the nearer it gets, so it never circles; one that reaches its
  target without the game's hit goes off on it; and one whose target goes, hides or can't be
  reached flies straight on and takes the next enemy in sight at once.
- **The Zodiac reaches farther.** The pulse also hits the enemies the game's pick leaves out: up to
  50 units without a tier and 4 more each tier (90 at most), round corners and above or below the
  camera, but never through a wall (see "Off-screen enemies").
- **Off-screen targets for more weapons.** With OpenRAC from pull request 767 on, the Synthenoid
  and Kilonoid drones, the Seeker Gun's seekers, the Miniturret Glove's turrets, the Shield Charger
  and Tesla Barrier and the Tesla Claw also take the enemies around Ratchet that are not on screen,
  in sight only. An older OpenRAC keeps their on-screen targets (one line in the log says so).

## 0.6.0

- **The armor tiers at the armor vendor.** The tiers left the weapon vendor's list: the armor
  vendor (the Megacorp Vendor that sells Tetrafiber to Carbonox) now sells them, as the game's next
  armor once you wear Carbonox, at their price, with the vendor's own preview of Ratchet in the
  armor for sale and a description of what the tier does. Buy one as you buy an armor (Cross, then
  yes); the next tier takes its place in the list.
- **The tiers' look.** Each tier is Carbonox, the armor Ratchet wears, repainted in the tier's color:
  the same model, plates and shading, in steel, azure, jade, gold, amethyst, rose, ember or Omega's
  cycling colors, with a rim that glows brighter at each tier (none at Alpha). The vendor's preview
  shows the tier for sale in its paint, so you see what you buy. The flat glow over the whole body
  is gone.
- Both need OpenRAC with mod interface 1.34. With an older OpenRAC the tiers you already have keep
  protecting you and glow as before, but the armor vendor cannot sell them.

## 0.5.3

- **PAL's vendor.** On the PAL disc the mod looked for the vendor's list at v2.00's address, so the
  tier entries (and the armor's and the Ship Shack's) never showed and their writes landed in other
  memory. It now uses PAL's own, checked against the disc's code.
- **Level-up popups on PAL and v2.00.** The game's level-up popup and message line were looked up
  under names those builds do not have, so a tier earned by XP only showed the mod's own notice
  there; they now show the game's popup, naming the tier.
- **The texts of each disc.** The vendor's "Mega" label under a tier entry and Tabora's and
  Grelbin's trade lines have other text ids on PAL and v2.00: the tier names and the challenge mode
  pay now show on those discs too.
- **PAL's 50 Hz.** PAL's game ticks fifty times a second, so every NG++ time counted in ticks ran a
  fifth longer there (overdrive, freezes, burns, slows, fields, the Tesla Claw's steady hits, last
  stand, notices) and its own shot speeds were a fifth slower. They are now in seconds on every disc.

## 0.5.2

- **Tiers follow your saves.** A tier bought or levelled up after your last save belongs to the game
  in progress only, like the bolts it cost: load any save, the same one included, and you get that
  save's tiers back, never newer ones. Buying a tier, loading another save and loading back no
  longer gives you the tier and your bolts back; a tier you saved stays with that save, through
  other saves, a restart and the launcher's export (see "Saves"). The armor and ship weapon tiers
  and the weapons' XP counts follow the same rule.
- **The RYNO II's path** (the Zodiac's too since 0.6.18) alternates XP and purchase: Heavy, Mega,
  Ultra, Alpha to Omega, Ultima (bought after Omega); older `tiers.txt` files are moved over once. Its
  bought tiers cost 6, 8, 10, 16, 25 and 40 million (Mega, Alpha, Gamma, Epsilon, Eta, Ultima) and its XP goals rise by a quarter. Its rockets split by chance at the low
  tiers (25% at Alpha up to 80% at Epsilon, always from Zeta), into homing rockets that split again
  at Omega and Ultima, and the split rockets fly, home in and leave their trails (the trails need
  OpenRAC develop with #712).
- **Gentler Clank sections** (a setting, on): while you play as Clank, every hit takes at most one
  of his four health points, after the challenge modes' scaling and modifiers.
- **Weapon fixes** from an audit of every weapon: shots made at another shot's end start clear of
  it and only rockets in range split; the Plasma Coil's, Plasma Storm's and Pulse Rifle's shots
  count as the hero's; the Zodiac's Omega fields, every Blitz Gun pellet's spark and the Tesla
  storm's hit work; the armor's last stand cuts the lethal hit.
- **Armor tiers** are sold at the weapon vendor as soon as you own Carbonox, and their entry keeps
  its place in the list.
- **Extra enemies** are placed on every planet (OpenRAC #707), also when a challenge mode starts
  within a level, and the run's modifier is named on screen when the challenge mode changes.
- **Windows:** `tiers.txt` is closed before it is rewritten, so the RYNO II's move works there.

