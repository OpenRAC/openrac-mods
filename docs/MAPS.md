# Publishing a planet (map)

A map is a planet made in [OpenRAC Editor](https://github.com/OpenRAC/OpenRAC-Editor),
saved as a `.openrac-map` file. It holds no code and no game bytes: the
launcher builds the planet from the player's own disc. Players install it from
**Mods** like any mod, or add the file by hand. On openrac.dev/mods planets have
their own **Planets** list.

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

   Maps are for Ratchet & Clank (`rac1`) only. The discs are some of `pal`,
   `ntsc`, `pal1` and `jp`. A map has no `api`, `requires` or `hooks`.

2. One map file per disc, each exported in OpenRAC Editor from the same
   project, with that disc's levels.

3. A release with the tag `<id>-v<version>` (`my-museum-v1.0.0`) or
   `v<version>`, and the files named `<id>-<version>-<disc>.openrac-map`:

   ```
   my-museum-1.0.0-pal.openrac-map
   my-museum-1.0.0-ntsc.openrac-map
   ```

   GitHub keeps a SHA-256 of each upload. Older uploads need a `SHA256SUMS`
   file in the release.

Then fill in [Submit a mod](https://git.openrac.dev/OpenRAC/openrac-mods/issues/new?template=.github%2fISSUE_TEMPLATE%2fsubmit-mod.yml)
with **Kind: Map**. The bot checks that the kind and the manifest's `type`
match.

## What the index checks

Each new map file is downloaded and checked once (`tools/map_check.py`):

- it matches its SHA-256;
- it is at most 256 MiB, and unpacks to at most 2 GiB;
- it holds only `map.json` and `data/<n>.bin`, nothing encrypted;
- `map.json` is map version 2, has a usable map id, and its disc is the one in
  the file name;
- all discs' files are the same map (one map id), and no other listed map has
  that id;
- every file it makes stays inside its pack, and every part stays inside its
  data and names a listed source.

A file that fails is not listed; the last good version stays. A file changed
after it was listed is ignored: the first one stays. You can test a file
yourself:

```sh
python3 tools/map_check.py my-museum-1.0.0-pal.openrac-map pal
```

The index cannot check that a map holds no game bytes. That is the maker's
job ([CONTENT.md](../CONTENT.md)); report a map that breaks it.

Maps are listed in `maps.json`, beside `index.json`. Launchers too old to
install maps never read it.
