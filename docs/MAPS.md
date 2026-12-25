# Publishing a planet (map)

A map is a planet made in [OpenRAC Editor](https://github.com/OpenRAC/OpenRAC-Editor),
saved as a `.openrac-map` file. It holds no code and no game bytes: the
game or the launcher builds the planet from the player's own disc. A planet is
listed like any mod: its files stay in its maker's repository, and the index only
names them. On openrac.dev/mods planets have their own **Planets** list.

| Game | Who gets it | Files |
|---|---|---|
| Ratchet & Clank (`rac1`) | Players install it from **Mods**, or add the file by hand | One per disc |
| Up Your Arsenal's online mode (`rac3`) | Game servers with `CUSTOM_MAPS=true` hand it out; nobody installs it | One for every disc |

**Share Map** in OpenRAC Editor saves the file. It stays in a repository of your
own: [RELEASING.md](RELEASING.md) shows how to make one and release a file on any
site. To be listed here the repository must be on GitHub for now. You only give us
its address, once.

## What your repository needs

1. An `openrac-mod.json` at the top (or in a folder of its own):

   ```json
   {
     "id": "my-museum",
     "name": "My museum",
     "author": "you",
     "version": "1.0.0",
     "type": "map",
     "description": "A small museum planet.",
     "games": {"rac1": ["pal", "ntsc"]}
   }
   ```

   A map is for one game. The discs of `rac1` are some of `pal`, `ntsc`, `pal1`
   and `jp`; an online map has `"games": {"rac3": ["pal", "ntsc"]}`. A map has no
   `api`, `requires` or `hooks`.

2. The map file. For `rac1` one per disc, each exported in OpenRAC Editor from
   the same project, with that disc's levels.

3. A release with the tag `<id>-v<version>` (`my-museum-v1.0.0`) or
   `v<version>`, and the files named `<id>-<version>-<disc>.openrac-map`:

   ```
   my-museum-1.0.0-pal.openrac-map
   my-museum-1.0.0-ntsc.openrac-map
   ```

   An online map has `online` in place of the disc: `my-arena-1.0.0-online.openrac-map`.

   GitHub keeps a SHA-256 of each upload. Older uploads need a `SHA256SUMS`
   file in the release.

Then fill in [Submit a mod](https://git.openrac.dev/OpenRAC/openrac-mods/issues/new?template=.github%2fISSUE_TEMPLATE%2fsubmit-mod.yml)
with **Kind: Map**. The bot checks that the kind and the manifest's `type`
match.

Only OpenRAC's own planets are in this repository: a folder with
`openrac-mod.json` and the map files, released like every other mod here.

## What the index checks

Each new map file is downloaded and checked once (`tools/map_check.py`):

- it matches its SHA-256;
- it is at most 256 MiB (an online map 32 MiB), and unpacks to at most 2 GiB;
- it holds only `map.json` and `data/<n>.bin`, nothing encrypted;
- `map.json` is map version 2, has a usable map id, and its disc is the one in
  the file name;
- all discs' files are the same map (one map id), and no other listed map has
  that id;
- every file it makes stays inside its pack, and every part stays inside its
  data and names a listed source;
- an online map is read whole, and one wrong number refuses it
  (`tools/online_map_file.py`).

A file that fails is not listed; the last good version stays. A file changed
after it was listed is ignored: the first one stays. You can test a file
yourself:

```sh
python3 tools/map_check.py my-museum-1.0.0-pal.openrac-map pal
python3 tools/map_check.py my-arena-1.0.0-online.openrac-map online
```

The index cannot check that a map holds no game bytes. That is the maker's
job ([CONTENT.md](../CONTENT.md)); report a map that breaks it.

Maps are listed in `maps.json`, beside `index.json`. Launchers too old to
install maps never read it.
