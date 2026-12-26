# Save states

Save the whole game at any moment and go back to it. For Ratchet & Clank, Going Commando and Up Your
Arsenal on OpenRAC's native port. Ten slots for each disc.

## Playing

| Key | What it does |
|---|---|
| Home | Save into the slot in use |
| End | Load the slot in use |
| Page Up, Page Down | The slot before, the slot after |

The keys can be changed in the mod's settings.

Everything is in OpenRAC's own menu too (the `` ` `` key under Escape, or Start+Select on a pad). Its
**Save states** tab has the *Slot* in use, *Save state* and *Load state*, and a list of all slots with the
planet and time of each. What you choose there happens once the menu is closed.

A state of another planet takes you to that planet first, then loads. It also loads from the title.

## What to know

- **An OpenRAC update can make old states stop working.** Most updates keep them. When one does not, the
  menu says *From another version, can't load* beside the slot. Keep saving in the game too.
- A state is only for the same game and disc.
- You can save only while you play: not in a menu, a cutscene or a loading level.
- Sounds stop when a state loads.
- Loading a state puts back the game, not the other mods: a mod that counts something by itself does
  not go back with it.
- Not for the online modes, and not allowed in speedruns: it is for practice.

It needs an OpenRAC version with mod interface 1.43. The launcher says so on an older one.

## How it works

The port makes and restores the snapshot (the mod SDK's `savestate_save` and `savestate_load`). The mod
keeps it, compressed, in its data folder: `<game>-<disc>/slot-<n>.state`. The file is written while
the game goes on, and an old state stays until the new one is whole. With it goes the port's
`savestate_format`: a port with the same number loads the state, whatever its version.

## Building

As every mod here: see the [README](../README.md#building). The tests are `save_states_core` and
`save_states_load`.
