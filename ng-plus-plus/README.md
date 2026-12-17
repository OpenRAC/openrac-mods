# NG++

New Game++ for Going Commando. Every weapon gets eight more upgrades after its last version, Alpha to
Omega. Challenge mode gets harder and pays more each time you start it again.

Works on the NTSC-U, PAL and NTSC-U v2.00 discs. Needs OpenRAC with mod interface 1.34 or newer.
With the mod off, the game plays as on the PlayStation 2.

## Install

In the launcher, open **Mods**, choose **Add from a link** and paste
`https://github.com/OpenRAC/openrac-mods`. Switch NG++ on and play.

## Weapon tiers

When a weapon reaches its last version, the vendor sells its next tier. You buy one tier, then earn
the next with XP, in turn:

| Tier | How you get it | Price | XP | Damage | Max ammo | Colour |
|---|---|---|---|---|---|---|
| Alpha | buy | Mega x1.5 | | x1.5 | x1.1 | lime |
| Beta | XP | | 8,000 | x2 | x1.2 | cyan |
| Gamma | buy | Mega x2.5 | | x2.5 | x1.3 | emerald |
| Delta | XP | | 12,000 | x3 | x1.4 | teal |
| Epsilon | buy | Mega x4 | | x3.75 | x1.5 | violet |
| Zeta | XP | | 16,000 | x4.5 | x1.6 | magenta |
| Eta | buy | Mega x6 | | x5.5 | x1.8 | crimson |
| Omega | XP | | 24,000 | x7 | x2 | rainbow |

- Prices start from the weapon's own Mega price (at least 150,000).
- The weapon, its shots and its effects glow in the tier's colour.
- The weapon's name shows its tier, for example "Beta Heavy Lancer".
- A few weapons work a little differently:
  - **Zodiac** and **RYNO II** get Heavy, Mega and Ultra first and **Ultima** last, twelve steps,
    priced 6 to 40 million bolts.
  - **Decoy Glove**: every tier is bought, because the decoy can't earn XP.
  - **Bomb Glove, Visibomb Gun, Tesla Claw, Walloper**: Alpha comes with XP.

## Perks

From **Gamma**, tiers do more than damage. They get stronger at **Epsilon** and **Omega**.
Some examples:

- The Lancer's shots bounce to other enemies.
- The Plasma Coil and the Tesla Claw chain to more enemies.
- RYNO II rockets split into smaller homing rockets.
- Decoys and sheep explode, and the shield zaps nearby enemies.
- The Lava Gun becomes the **Ice Gun**: it freezes enemies in ice and shatters them. A setting
  turns it into a fire gun instead.

Twenty kills in a row with one tiered weapon give ten seconds of overdrive.

## Armour and ship

- **Armour**: once you wear Carbonox, the armour vendor sells eight armour tiers. Each one takes
  more off every hit.
- **Ship**: Slim Cognito's Ship Shack sells eight ship weapon tiers for raritanium. Each one hits
  harder and fires faster.
- Every two weapons at Omega give Ratchet one more health step, up to the game's most of 80.

## Challenge mode

From the second challenge mode on, each new game is harder and pays more:

| Challenge mode | Enemy health | Enemy damage | Bolts |
|---|---|---|---|
| 1st | x1 | x1 | x1 |
| 2nd | x3.75 | x1.375 | x2.25 |
| 3rd | x6 | x1.75 | x3.75 |
| 4th | x9 | x2.125 | x6 |
| 5th on | up to x10.5 | up to x4 | x9 |

- Bosses get extra health on top.
- More enemies appear. From the third challenge mode some of them are **elites**: tougher, and
  they drop more.
- Each new game has a **modifier**: Swarm, Elite guard, Volatile or Bounty.
- Part of each drop comes as **platinum bolts** (worth 5 gold) and **obsidian bolts** (worth 25
  gold). A longer kill streak gives more of them.
- Races, arenas and trades pay more too.

## Settings

You can switch most parts off in the launcher: perks, the Ice Gun, extra enemies, elites,
modifiers, tougher enemies (and how much tougher), bolt scaling, space missions, the ship's look,
Clank's gentler sections and tier names on screen.

## Saves

Your tiers are saved with each game save, in the mod's own `tiers.txt`. Loading a save gives you
the tiers you had when you made it. The launcher's save editor can change them.

## More

- [docs/details.md](docs/details.md): every rule and number, and how the mod works inside.
- [docs/CHANGELOG.md](docs/CHANGELOG.md): what changed in each version.
