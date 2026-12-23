# The mod index

Every mod here, and external mods listed in [`index/`](../index), make up the
mod index: `index.json` on this repository's `index` pre-release, which the
OpenRAC website's mod pages and the launcher read. It is rebuilt every hour
by Crow CI ([`.crow/index.yaml`](../.crow/index.yaml)) and signed.

- **A mod in this repository** is listed by itself from its releases. An
  optional `<folder>/listing.json` adds a short description, tags, impact,
  `aiAssisted` (`true` or `false`: whether AI tools helped make it, stated mod
  by mod and shown on its page), links, mods it recommends or suggests, and
  media (`icon`, `banner`,
  `screenshots: [{src, caption}]`, `videos: [{youtube, caption}]`, paths inside
  the folder; videos are YouTube links only), and `readmeFile` (below).
- **A mod in your own repository** is a pull request adding
  `index/<id>.json`: the same fields plus `repo` and `path` (the mod's folder,
  `""` for the top). Your releases need `<id>-v<version>` (or `v<version>`)
  tags with the archives the SDK's workflow makes (`SHA256SUMS` is optional when
  GitHub gives each archive a digest); new
  releases are picked up by themselves. If `openrac-mod.json` has no `author`,
  the index shows the repository's owner.
- **A modpack** is `index/<id>.json` with `type: pack`, `name`, `author`,
  `description` and `versions: [{version, released, requires}]`: it installs
  the mods its `requires` names. A `requires` item may give that mod's settings
  values, by key: `{"id": "rac1-enhanced-movement", "settings": {"camera":
  "rac2"}}`. The index keeps only the keys the mod's manifest declares, with
  values it takes. The launcher sets them when the pack is installed or
  updated, never over a value the player chose. A change of mods or settings is
  a new pack version.

- **Without git**: the [Submit a mod](https://git.openrac.dev/OpenRAC/openrac-mods/issues/new?template=.github%2fISSUE_TEMPLATE%2fsubmit-mod.yml)
  issue form on git.openrac.dev (never a GitHub issue). A bot checks it, takes
  the pictures you add, and opens the pull request, within the hour. *Remove my
  mod* works the same way. You need write access to the mod's repository. A
  maintainer checks that and merges the pull request. At most 3 open
  submissions per account;
  ids and names with "OpenRAC" are only for the mods of this repository.
- **Your listing lives in your repo**: `openrac-listing.json` next to your
  `openrac-mod.json` takes the same fields as `listing.json` (not `id` or
  `featured`). It is read every hour and wins over `index/<id>.json`.
  `openrac-revoked.json` (`[{"versions": ["1.2.0"], "reason": "..."}]`) pulls
  versions: launchers turn them off.
- **New versions publish by themselves**: every hour, 1 h after the release, once
  the checks pass. Nobody reviews each version.

### Labels

Every mod carries one label (`trust` in `index.json`), the first that applies:

| Label | When |
|---|---|
| OpenRAC | the mod's folder is in this repository (its code came in by reviewed PRs) |
| Verified | its id is in `trust/verified.json` `mods`, or its GitHub owner in `owners`: a maintainer looked at it when it was added |
| Trusted author | its GitHub owner is in `trust/trusted.json`: not checked by a person |
| Not checked | none of these |

The lists change only by a pull request a maintainer merges (`.forgejo/CODEOWNERS`
asks for their review); removing a line takes the label back. They hold GitHub
logins only, no names. An owner may carry its numeric GitHub `id`, which keeps
the label when the account is renamed.

### The scan

`tools/binary_scan.py` reads every new native version's libraries (import
tables and strings; nothing is run):

- **Labels** (`scan.labels` on the version, `scan.new` for what the version before
  could not do): Network, Starts programs, Loads code, Executable memory, Clipboard.
- **Held for review**: reads saved passwords or keys, reaches other processes,
  watches the keyboard or screen, changes system settings, telling strings
  (`cmd.exe`, PowerShell, browser password files, Discord or Telegram API,
  `.onion`, wallets, `.ssh`, mining pools), or a file that cannot be read. The
  version is not published, the mod gets `held` (the site and the launcher hide
  it; players keep the version they have) and the bot opens a `held` issue. A
  maintainer labels it `cleared` (the findings go into `index/cleared.json`;
  later versions with the same findings pass) or `revoke`.

`built` on the newest native version says `ci` when GitHub's build
attestation shows a workflow of the mod's repo built it from its tag, else
`hand`. It is checked every hour.

### What is published

On the `index` pre-release: `index.json` (signed), `details-<id>.json` (readme
and changelogs, each named with its SHA-256 in `index.json`), `picks.json`
(the weekly picks: three mods per game, Monday 00:00 UTC, OpenRAC, Verified or
Trusted only, at most one per author and one OpenRAC mod, none picked in the
last 4 weeks; `index/picks-pin.json` pins one until a date), `held.json` and,
once launchers read it, `community.json` (signed): new Not checked mods, which
older launchers never see.

`index/policy.json` turns each part on or off without a revert:

| Key | Default | |
|---|---|---|
| `review` | `"scan"` | `"approve"`: external native versions wait for `approved` on a review issue (`index/approved.json`) |
| `community` | `false` | new Not checked mods go to `community.json` |
| `selfMerge` | `true` | a listing PR merges by itself when its author owns the mod's repository (not for Forgejo issues) |
| `slimIndex` | `false` | readme and changelogs only in `details-<id>.json` |
| `picks` | `true` | the weekly picks |
| `provenanceRequired` | `false` | an external native version must be built by CI |

- The bot runs on Crow CI as `openrac-ci`. It answers Forgejo issues and opens the pull requests.
  A maintainer confirms each submission before it merges. Within the hour after a pull request
  is closed, the issue's comment says if it was merged; a merged one closes the issue. The
  set-up and secrets are in [`.crow/README.md`](../.crow/README.md).
- If publishing fails, the bot opens an `index-broken` issue (and closes it once a
  publish works again).

The mod's page shows its `README.md`, read at the newest release's tag. A
README written for developers can leave the page to one written for players:
`readmeFile` is a Markdown file (`.md`) in the mod's folder, a path from it
(no `..`, not absolute), read at the same tag.

```json
{
  "id": "my-mod",
  "repo": "https://github.com/you/my-mod",
  "path": "",
  "readmeFile": "HUB.md"
}
```

If that tag has no such file, the page shows `README.md` and the index build
warns. The index records the file the page came from as the mod's
`readmeFile` (`README.md` when the listing names none or it was not there), so
the page's relative links and images resolve against that file's folder.

Tags and impact come from fixed lists, in [`index/schema.json`](../index/schema.json).
Check before you open the pull request:

```sh
python3 tools/build_index.py --check                     # the whole index
python3 tools/build_index.py --check-entry index/<id>.json
```

Every listed mod follows the [content rules](../CONTENT.md).
