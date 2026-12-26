# Mods for Ratchet & Clank on OpenRAC

> [!WARNING]
> ## Add your mod with a Forgejo issue
>
> **[Submit a mod on git.openrac.dev](https://git.openrac.dev/OpenRAC/openrac-mods/issues/new?template=.github%2fISSUE_TEMPLATE%2fsubmit-mod.yml)**
>
> - Mod submissions, removals and reports go to **Forgejo issues** only.
> - **Do not open GitHub issues.** Nobody reads them and the bot ignores them.
> - Sign in to git.openrac.dev with your Discord account.

> [!IMPORTANT]
> **openrac-mods has moved to [git.openrac.dev](https://git.openrac.dev/OpenRAC/openrac-mods)**
>
> - **This GitHub repository** stays up to date, but it is a read-only mirror
> - **Pull requests:** [sign in](https://git.openrac.dev/user/login) with your Discord account
> - **Mod submissions:** only on [Forgejo issues](https://git.openrac.dev/OpenRAC/openrac-mods/issues/new/choose), never on GitHub
> - **Downloads** are on [Forgejo releases](https://git.openrac.dev/OpenRAC/openrac-mods/releases)

Mods for [OpenRAC](https://github.com/OpenRAC/OpenRAC), the native PC port of
Ratchet & Clank. Install them in the OpenRAC launcher's **Mods** tab.

- **Native mods** are small libraries built with the mod SDK. They run with
  the game's rights.
- **Script mods** are Luau files. They run in a sandbox and need no build.
- **Planets** are levels made in [OpenRAC Editor](https://github.com/OpenRAC/OpenRAC-Editor).
  The launcher installs those of Ratchet & Clank; game servers hand out those of
  Up Your Arsenal's online mode. See [docs/MAPS.md](docs/MAPS.md).

## Mods here

| Mod | Kind | What it does |
|---|---|---|
| [lock-strafe](lock-strafe/README.md) | native | Strafe as in Going Commando |
| [button-swap](button-swap/README.md) | script | Swap two buttons |
| [keyboard-mouse](keyboard-mouse/README.md) | native | Keyboard and mouse controls |
| [item-randomizer](item-randomizer/README.md) | native | Shuffle gadgets, weapons and gold bolts |
| [difficulty](difficulty-mod/README.md) | native | Sliders for enemies, damage, prices and more |
| [live-splits](live-splits/README.md) | native | Split LiveSplit at each planet |
| [dualsense](dualsense/README.md) | native | DualSense buttons, light bar and rumble |
| [ammo-max](ammo-max/README.md) | native | Buy max ammo, refill all weapons |
| [xbox-icons](xbox-icons/README.md) | native | Xbox button icons |
| [multiplayer](multiplayer/README.md) | native | Online co-op for up to 4 players |
| [cheats](cheats/README.md) | native | Invincibility, infinite ammo, bolts |
| [save-states](save-states/README.md) | native | Save and load the whole game at any moment |
| [archipelago](archipelago/README.md) | native | Play in an Archipelago multiworld |
| [NG++](ng-plus-plus/README.md) | native | Eight more weapon tiers in Going Commando |

Each mod's README says which games and discs it supports.

## Installing a mod

In the launcher, open **Mods**, choose **Add from a link** and paste
`https://github.com/OpenRAC/openrac-mods`. Pick a mod and press **Install**.
The launcher checks the file and offers updates.

A mod that can't load says why, and the game starts without it. **Purist
mode** in Settings starts the game with no mods. Install native mods only
from sources you trust.

## Add your mod to the list

First put it in a repository of your own and make a release: [docs/RELEASING.md](docs/RELEASING.md).

Fill in the [Submit a mod](https://git.openrac.dev/OpenRAC/openrac-mods/issues/new?template=.github%2fISSUE_TEMPLATE%2fsubmit-mod.yml) form on **Forgejo issues**. Do not use
GitHub issues. A bot checks the form and opens a pull request within the hour.
A maintainer merges it. New versions of your mod then publish by themselves.

Details (listing files, labels, the scan, policy): [docs/INDEX.md](docs/INDEX.md).
Every listed mod follows the [content rules](CONTENT.md).

## Making your own

Start with the SDK's [modding guides](https://github.com/OpenRAC/OpenRAC/blob/master/sdk/docs/README.md)
and [getting started](https://github.com/OpenRAC/OpenRAC/blob/master/sdk/docs/getting-started.md).

## Building

Script mods need no build. Native mods need CMake 3.20+, a C/C++17 compiler
(Clang, GCC or MSVC), Ninja (optional) and Python 3. They build against the
released mod SDK pinned in [sdk.lock](sdk.lock).

```sh
git clone https://git.openrac.dev/OpenRAC/openrac-mods.git
cd openrac-mods
python3 tools/fetch_sdk.py          # the pinned SDK into .sdk/
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build
```

- Another SDK: pass `-DOPENRAC_SDK=<folder>`.
- Windows: use an "x64 Native Tools Command Prompt" of Visual Studio.
- To try a build, add `build/package/<target>` in the launcher's Mods tab.
- Package: `.sdk/openrac-mod-sdk-<version>/tools/package_mod.py <folder> -o dist`.

[Crow CI](.crow/README.md) builds and tests every mod. A release is one mod:
a manual Crow run with `RELEASE=<id>`. Nobody pushes a tag by hand. Forgejo keeps
each mod's two newest releases.

## Adding a mod to this repository

- One folder per mod, with `openrac-mod.json`, sources and a `README.md`.
- A native mod has a `CMakeLists.txt` that calls `openrac_add_mod()` and a line
  `openrac_mod_folder(<folder>)` in the top `CMakeLists.txt`. Copy the SDK's
  [template](https://github.com/OpenRAC/OpenRAC/tree/master/sdk/template)
  or [template-script](https://github.com/OpenRAC/OpenRAC/tree/master/sdk/template-script).
- Commits use [Conventional Commits](https://www.conventionalcommits.org/) with
  the mod's id as scope: `feat(lock-strafe): ...`.
- Native code follows OpenRAC's
  [coding conventions](https://github.com/OpenRAC/OpenRAC/blob/develop/port/docs/CODING_CONVENTIONS.md),
  in C++17 through the SDK's `openrac/mod.hpp`. Reach the game only through
  the SDK's C ABI and hook points. Save only in the mod's `data_dir`.
- Nothing from the game's discs (code, data, text, pictures) goes here.

## License

The mods here are GPL-3.0-or-later ([LICENSE](LICENSE)). The mod SDK is MIT,
so mods elsewhere may pick their own license. `tools/fetch_sdk.py` is the
SDK's file and keeps its MIT notice.
