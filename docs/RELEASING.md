# Release your mod

Your mod or planet lives in a repository of your own, on any site you like:
GitHub, GitLab, Codeberg, or a Forgejo or Gitea server. You keep the files, and
we never copy them. The names of the buttons differ a little from site to site.

**The list on openrac.dev/mods reads GitHub only for now.** From any other site,
give players the link to the file: they add it in the launcher's **Mods** tab. A
planet for Up Your Arsenal's online mode goes to a server owner instead, for the
server's `maps` folder.

## 1. Make a repository

1. Sign in and choose **New repository** (GitLab: **New project**).
2. Name it like your mod's id, for example `my-museum`.
3. Make it **public**. In a private one nobody can download your files.
4. Let the site add a README, so the repository is not empty.

## 2. Add your files

Use **Upload files** on the repository's page, or git:

```sh
git clone <the repository's address>
cd my-museum
# copy openrac-mod.json here
git add openrac-mod.json
git commit -m "Add my museum"
git push
```

What `openrac-mod.json` holds is in [MAPS.md](MAPS.md) for planets and in the
SDK's [modding guides](https://github.com/OpenRAC/OpenRAC/blob/master/sdk/docs/README.md)
for mods. Never upload files of the game.

## 3. Make a release

A release is one version of your mod, with its files.

1. Open **Releases** and choose **New release**.
2. Type a new tag: `v` and the version in `openrac-mod.json`, such as `v1.0.0`.
   Let it point to your main branch.
3. Write a line about what is new.
4. Attach the files players need (a planet's `.openrac-map`, a mod's `.zip`) and
   wait until they are uploaded. If your site takes only links there, upload the
   file to its package registry first and link it.
5. Publish it. Then open the file's link in a private window: the download must
   start without signing in.

## 4. A new version

1. Raise `version` in `openrac-mod.json` and commit it.
2. Make a new release with the new tag and the new files.

Do not change the files of an old release: their checksums are known, and changed
files are refused.
