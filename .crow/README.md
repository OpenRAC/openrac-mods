# Crow CI

The CI of openrac-mods runs on [Crow CI](https://ci.openrac.dev). Release files and the mod index
live on this repository's [Forgejo releases](https://git.openrac.dev/OpenRAC/openrac-mods/releases).
Each mod keeps its two newest releases there; CI deletes older ones.

Every job is one step that runs `.crow/scripts/ci.sh JOB`. Tools come from `pixi.toml` at the
versions `pixi.lock` pins (`setup_pixi` in `scripts/lib.sh`). Every image, the clone plugin too,
is pinned by digest, and pixi by SHA-256. A package whose files went missing (a killed job) is
installed again. Network calls to Forgejo and GitHub are tried again on a network failure
(`tools/ci_retry.py`); a call that may have changed something is never sent twice.

## What runs when

| Event | What runs |
|---|---|
| Pull request | Nothing |
| Merge queue batch (push to `queue/master`) | The checks the change needs: `lint`, `tools`, `build`, `scripts`, `apworld` |
| Push to `master` | `index` |
| Tag | Nothing. Forgejo makes a release's tag when CI publishes it |
| Cron `hourly` | `bot`, then `index` |
| Manual run | See the variables below |

Manual run variables:

| Variable | What it does |
|---|---|
| `ONLY` | Run only these checks, comma separated: `build`, `build/macos`, `apworld/313`, `tools` |
| `RELEASE` | Release these mods from `master`: ids or folders, comma separated |
| `DRY_RUN=true` | With `RELEASE`: check and build, upload nothing. Works on any branch |
| `ALLOW_OLDER=true` | With `RELEASE`: allow a version that is not newer than the mod's last release |
| `INDEX=true` | Build and publish the index now |
| `BOT=true` | Run the listing bot now |
| `ISSUE=<number>` | Run the listing bot on one issue, even if it answered it before |

## Checks

| Workflow | System | Agent |
|---|---|---|
| `build` | Linux x86_64 (Ubuntu 22.04 image), Android arm64 | docker or podman |
| `build` | Windows x86_64 (Visual Studio's compiler) | hyperv |
| `build` | macOS arm64 and x86_64 (Apple's compiler) | tart or local |
| `scripts`, `apworld`, `tools`, `lint` | Linux | docker or podman |

A Linux library may need only glibc 2.35 and the libstdc++ of GCC 12 (Ubuntu 22.04). The build
checks it. Linux arm64 and Windows arm64 are not built.

`scripts` packages the script mods and checks the planets (folders with `"type": "map"`).

A batch runs only what its change can affect. `ci.sh` compares the batch with the `master` commit
it starts from; a check that is not needed ends green with "not needed". `build` builds and tests
only the native mods the batch changed, and those whose `CMakeLists.txt` uses one of them
(`../<folder>/`, like `archipelago` uses `item-randomizer`). A change outside the mod folders (the
top `CMakeLists.txt`, `sdk.lock`, CI scripts, pixi) builds every mod. The workflows have no
`path` filters: Forgejo's push event lists only a few of a push's commits.

`build` runs a mod's tests one by one, then the tests with the CTest label `parallel` all at once.
Give that label to slow tests that share no files, like the item randomizer's seed sweep.

## Releasing a mod

A release is one mod at one version: `<id>-v<version>` on a commit of `master`. Bump the
version in the mod's `openrac-mod.json` once after its last release, in the pull request.

To release, open Crow, press **Run pipeline** on `master` and set `RELEASE=<id>`. Try it first with
`DRY_RUN=true`. That is the only way. Never push a release tag by hand: Forgejo makes the tag
when CI publishes the release, and a pushed tag starts nothing.

What happens:

1. `tools/mod_release.py plan` checks the release. It stops when:
   - the version is not `X.Y.Z` or is not newer than the mod's last tag (`ALLOW_OLDER=true`
     allows it),
   - the tag is on another commit already (bump the version),
   - a manual release is not on `master` (except with `DRY_RUN=true`),
   - `sdk.lock` points at an unreleased SDK (`dev_ref`).
2. `build`, `scripts` and `apworld` build only that mod. Each job puts its files on the draft
   release `<id>-v<version>` on Forgejo, with a list of them and the commit they were built from
   (`tools/forge_release.py stage`).
3. `release` checks that every file on the draft comes from this commit's builds and that none
   is missing. It joins the archives into `<id>-<version>.zip`, adds `SHA256SUMS` and publishes
   the release. Forgejo makes the tag. Then the mod's older releases are deleted: the two newest
   stay. Their tags stay too. Then `index` runs.

A version with a suffix (`1.2.0-beta.1`) is published as a pre-release. Files staged from
another commit stop the release, so two runs never mix their files.

A failed build publishes nothing; restart the pipeline. A published release is never changed:
a second run finds it published and stops. A file left on a draft by hand stops the release
until it is removed.

The index lists only the releases that are there, so two versions per mod. A deleted release's
download count is kept (`stats.json`, `carried`), so a mod's total never goes down.

## The index

`index` builds `index.json` from `master`'s newest commit (never an older one), makes the
pictures with no network, signs `index.json`, `community.json` and `maps.json` with minisign, and
uploads them to the `index` pre-release on Forgejo. It publishes nothing when the live index has
the same or a newer serial (another run was first). Then it opens or updates the review and held
issues, and makes missing GitHub Discussions. A failure keeps the last good index and opens or adds
to the `index-broken` issue; the next good run closes it.

This repository's mods are read from Forgejo. Listed mods of other authors are read from GitHub.

GitHub is read with no token, so it allows 60 API calls an hour. The build keeps GitHub's answers
in `github-cache.json` on the `index` pre-release and spends at most 40 calls a run: on new repos
first, then on repos whose tags changed, then on the ones not read for the longest. It first asks GitHub how
many calls are left this hour, so a second run right after another reads less and fails nothing. A new version
shows within an hour; download counts of the other mods can be a few hours old.

## The listing bot

Issues, code and pull requests are on Forgejo. Crow has no issue event, so `bot` runs every hour
and on a manual run. It reads the open issues (`tools/forge_issues.py`) and hands each to
`tools/submit_bot.py`:

- a form (by its label or its title, `Submit:`, `Remove:`, `Revoke:`): checks it, opens the pull
  request, writes the checklist comment;
- `approved` on a review issue, `cleared` or `revoke` on a held issue: writes the list to
  `master`.

An issue is answered once. The bot's checklist comment keeps a hidden key of what it answered.
Editing the form, or labelling it again, makes the bot answer it again. `ISSUE=<number>` answers
one issue at once. Issues the old GitHub workflow answered count as answered: no duplicates.

The pull request's body starts `From #<issue>` (`From GH-<issue>` before the issues moved). Each run
looks at the bot's closed pull requests. The checklist comment gets a status line: done (merged,
and the issue is closed) or not added (closed without merge, and why). Once per pull request.
The bot's pull requests moved from GitHub (poster Ghost, body `From #<issue>`) count too. When
their form is edited, the bot pushes to the same `listing/<id>` branch, so the open pull request
gets the change; no second one is opened.

The bot is the Forgejo user `openrac-ci`. Maintainers for labels are those with owner or admin
rights on `OpenRAC/openrac-mods` on Forgejo.

A Forgejo account is not a GitHub account, so the bot can't tell who owns a mod's repository. A
maintainer confirms it before merging (the pull request body says so), and nothing merges by
itself.

Issues moved from GitHub are Forgejo's Ghost's. The bot's old comments there still count as its
own, and their forms are not answered again.

## Set-up

### Forgejo

- Issues on (the repository's own tracker). The issue forms are read from `.github/ISSUE_TEMPLATE`.
- The `CI` team (`openrac-ci`) needs Issues: write. To read who is a maintainer, `openrac-ci` needs
  admin rights on the repository: Forgejo shows other users' rights only to admins.
- The push mirror to GitHub with "sync when commits are pushed".
- `master` protected: push allowed for `openrac-ci`, required status `queue`, apply to
  administrators. "Allow manual merge" on (the queue squashes each pull request and marks it
  merged). The merge queue (`OpenRAC/merge-queue`) needs
  `OpenRAC/openrac-mods` in the matrix of its `.crow/tick.yaml`.
- Releases on (the repository's units). The `index` tag and the `<id>-v*` tags not protected
  against `openrac-ci`.

The OpenRAC organization is for signed-in users only, so every step that reads Forgejo after the
clone uses `forgejo_repo_token` (in an HTTP header, never in a URL or the git config). A batch
gets no token and fetches nothing: the clone holds what it needs.

### Crow

- Activate the repository. Repository settings: not trusted. Timeout 120 minutes.
- A cron job named `hourly`, schedule `@hourly`, branch `master`.

### Secrets

| Secret | Events | Used by |
|---|---|---|
| `forgejo_repo_token` (organization) | push, cron, manual | releases (also the builds' release step), `index`, `bot`: the `openrac-ci` bot's token (repository and issue read and write, user read) |
| `github_app_id`, `github_app_key` | push, cron, manual | `index`: OpenRAC's GitHub App, installed on `OpenRAC/openrac-mods` with Discussions read and write, for the mods' GitHub Discussions |
| `mod_index_minisign_key`, `mod_index_minisign_password` | push, cron, manual | `index`: the minisign secret key file's text and its password |

No secret is given to pull requests. A merge queue batch is a push: its steps name no secret.
Review changes to `.crow/` before a pull request goes into the queue.

### Caches

As in OpenRAC: a host folder mounted at `/ci-cache` (docker, podman), `/var/cache/openrac-ci`
(local), or the runner's cache server at `GATEWAY:8780` (hyperv, tart VMs). The pixi
environments go there.
