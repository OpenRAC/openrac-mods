# Crow CI

The CI of openrac-mods runs on [Crow CI](https://ci.openrac.dev). Release files and the mod index
live on GitHub Releases, where the launcher and openrac.dev read them. Forgejo keeps no release
files. Forgejo's push mirror copies branches and tags to GitHub.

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
| Tag `<id>-v<version>` | That mod's release, then `index`. A tag CI pushed itself runs nothing |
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

A batch runs only what its change can affect. `ci.sh` compares the batch with the `master` commit
it starts from; a check that is not needed ends green with "not needed". `build` builds and tests
only the native mods the batch changed, and those whose `CMakeLists.txt` uses one of them
(`../<folder>/`, like `archipelago` uses `item-randomizer`). A change outside the mod folders (the
top `CMakeLists.txt`, `sdk.lock`, CI scripts, pixi) builds every mod. The workflows have no
`path` filters: Forgejo's push event lists only a few of a push's commits.

`build` runs a mod's tests one by one, then the tests with the CTest label `parallel` all at once.
Give that label to slow tests that share no files, like the item randomizer's seed sweep.

## Releasing a mod

A release is one mod at one version: the tag `<id>-v<version>` on a commit of `master`. Bump the
version in the mod's `openrac-mod.json` once after its last release, in the pull request.

Two ways to start one:

1. Crow: **Run pipeline** on `master` with `RELEASE=<id>`. Try it first with `DRY_RUN=true`.
2. Push the tag `<id>-v<version>` to Forgejo. The manifest on that commit must have that version.

What happens:

1. `tools/mod_release.py plan` checks the release. It stops when:
   - the version is not `X.Y.Z` or is not newer than the mod's last tag (`ALLOW_OLDER=true`
     allows it),
   - the tag is on another commit already (bump the version),
   - a tag is pushed on a commit that is not in `master`'s last 500 commits,
   - a manual release is not on `master` (except with `DRY_RUN=true`),
   - `sdk.lock` points at an unreleased SDK (`dev_ref`).
2. `build`, `scripts` and `apworld` build only that mod. Each system uploads its archive to the
   draft GitHub release `<id>-v<version>`.
3. `release` checks that the draft holds every system's archive and nothing else, joins them
   into `<id>-<version>.zip`, adds `SHA256SUMS`, pushes the tag to Forgejo, waits for the mirror
   to bring it to GitHub, and publishes the release. Then `index` runs.

A version with a suffix (`1.2.0-beta.1`) is published as a pre-release. A draft belongs to the
run that last took it: a newer run (a restart, or a second `RELEASE` run) takes it over and the
older one stops, so two runs never mix their files.

A failed build publishes nothing; restart the pipeline. A published release is never changed:
a second run finds it published and stops. CI deletes no release and no file. A file left on a
draft by hand stops the release until it is removed.

## The index

`index` builds `index.json` from `master`'s newest commit (never an older one), makes the
pictures with no network, signs `index.json`, `community.json` and `maps.json` with minisign, and
uploads them to the `index` pre-release on GitHub. It publishes nothing when the live index has
the same or a newer serial (another run was first). Then it opens or updates the review and held
issues, and makes missing GitHub Discussions. A failure keeps the last good index and opens or adds
to the `index-broken` issue on GitHub; the next good run closes it.

The tag `index` must stay on Forgejo: the push mirror deletes GitHub tags that Forgejo lacks.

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

A Forgejo account is not a GitHub account. So a mod's GitHub repository names the Forgejo logins
that speak for it, one per line, in `.openrac/forgejo` (only someone who can push there can add
it). Named: the bot treats the author as the repository's owner, and the pull request merges by
itself (policy `selfMerge`). Not named, or no file: a maintainer confirms before merging; the pull
request body says so.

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
- The `index` tag and the `<id>-v*` tags not protected against `openrac-ci`.

The OpenRAC organization is for signed-in users only, so every step that reads Forgejo after the
clone uses `forgejo_repo_token` (in an HTTP header, never in a URL or the git config). A batch
gets no token and fetches nothing: the clone holds what it needs.

### Crow

- Activate the repository. Repository settings: not trusted. Timeout 120 minutes.
- A cron job named `hourly`, schedule `@hourly`, branch `master`.

### Secrets

| Secret | Events | Used by |
|---|---|---|
| `forgejo_repo_token` (organization) | push, tag, cron, manual | releases (also the builds' release step), `index`, `bot`: the `openrac-ci` bot's token (repository and issue read and write, user read) |
| `github_app_id`, `github_app_key` | push, tag, cron, manual | releases, `index`: OpenRAC's GitHub App, installed on `OpenRAC/openrac-mods` with Contents and Discussions read and write |
| `github_read_token` | push, tag, cron, manual | `tools`, `index`, `bot`: a GitHub token with no rights: a classic token with no scope ticked and no expiry, or a fine-grained one with "Public repositories (read-only)". It lifts the API limit. It may reach a batch's code, so give it nothing else |
| `mod_index_minisign_key`, `mod_index_minisign_password` | push, tag, cron, manual | `index`: the minisign secret key file's text and its password |

No secret is given to pull requests. A merge queue batch is a push: its steps name no secret but
`github_read_token`. Review changes to `.crow/` before a pull request goes into the queue.

### Caches

As in OpenRAC: a host folder mounted at `/ci-cache` (docker, podman), `/var/cache/openrac-ci`
(local), or the runner's cache server at `GATEWAY:8780` (hyperv, tart VMs). The pixi
environments go there.
