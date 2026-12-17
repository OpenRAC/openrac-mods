#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
#
# The jobs of the Crow workflows (.crow/*.yaml). Each workflow step runs one job: every Docker step
# is a new container. The first thing each job does is install its tools from pixi (lib.sh).
#
#   .crow/scripts/ci.sh JOB [ARG]
#
# Checks: lint, tools, build SYSTEM, scripts, apworld PYTHON.
# Releases: release-publish (after the builds), see tools/mod_release.py.
# The index: index-build, index-media, index-publish, index-issues, index-discussions,
# index-broken, index-fixed.
# The listing bot: bot.
#
# What starts a run (pull requests run nothing; .crow/README.md):
#   push to queue/master  a merge queue batch: the checks its change needs
#   push to master        the index
#   tag <id>-v<version>   that mod's release
#   cron "hourly"         the listing bot, then the index
#   manual                ONLY, RELEASE, DRY_RUN, INDEX, BOT, ISSUE
set -euo pipefail

job=${1:?usage: ci.sh JOB [ARG]}
arg=${2:-}

# shellcheck source=.crow/scripts/lib.sh
. "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

# The jobs need bash 4.3 or newer. macOS has only 3.2: the tools from pixi.lock bring a newer
# one, which then runs this job from the start.
if (( BASH_VERSINFO[0] * 100 + BASH_VERSINFO[1] < 403 )); then
    setup_pixi
    exec "$CONDA_PREFIX/bin/bash" "$0" "$@"
fi

event=${CI_PIPELINE_EVENT:-manual}
branch=${CI_COMMIT_BRANCH:-}
gh_release() { python3 tools/github_release.py "$@"; }
forge() { python3 tools/forge.py "$@"; }
forge_repo() { echo "${CI_FORGE_URL:-https://git.openrac.dev}/${CI_REPO:-OpenRAC/openrac-mods}.git"; }

# --- what the run is for ---

# Whether this run is a merge queue batch.
batch() { [ "$event" = push ] && [[ $branch == queue/* ]]; }

# The master commit a batch starts from: the merge queue puts one merge per pull request on it.
# The clone has the whole history, so nothing is fetched (a step has no sign-in after the clone).
batch_base() {
    local sha=HEAD
    while git log -1 --format=%s "$sha" | grep -Eq "^Merge pull request '.*' \(#[0-9]+\) from .+ into master$" \
        && git rev-parse -q --verify "$sha^2" > /dev/null; do
        sha=$(git rev-parse "$sha^1")
    done
    git rev-parse "$sha"
}

# The files a batch changes against master.
changed_files() {
    if [ ! -f "$out/changed.txt" ]; then
        git diff --name-only "$(batch_base)" HEAD > "$out/changed.tmp"
        mv "$out/changed.tmp" "$out/changed.txt"
    fi
    cat "$out/changed.txt"
}

# Whether a batch touches any of the paths (shell patterns). Needs git: call it after setup_pixi.
touches() {
    batch || return 0
    local files file pattern
    files=$(changed_files) || { echo "could not list the batch's changes" >&2; exit 1; }
    while IFS= read -r file; do
        for pattern in "$@"; do
            # shellcheck disable=SC2053
            [[ $file == $pattern ]] && return 0
        done
    done <<< "$files"
    return 1
}

# The native mod folders a batch must build and test, ";"-separated: the changed ones and those
# whose CMakeLists.txt uses one of them (../<folder>/). "all" when it is not a batch or a change is
# outside the mod folders (the top CMakeLists.txt, sdk.lock, CI scripts, tools, pixi); empty when
# no native mod changed.
batch_mods() {
    batch || { echo all; return 0; }
    local files file top folder
    files=$(changed_files) || { echo "could not list the batch's changes" >&2; exit 1; }
    declare -A changed=()
    while IFS= read -r file; do
        [ -n "$file" ] || continue
        top=${file%%/*}
        if [ "$top" = "$file" ] || [ ! -f "$top/openrac-mod.json" ]; then
            case $file in
                # Read by no build.
                .crow/build.yaml | tools/*sdk.py) ;;
                *.md | index/* | trust/* | docs/* | tools/* | .forgejo/* | .github/* | .crow/*.yaml) continue ;;
            esac
            echo all
            return 0
        fi
        changed[$top]=1
    done <<< "$files"
    for folder in */; do
        folder=${folder%/}
        [ -f "$folder/CMakeLists.txt" ] || continue
        for top in "${!changed[@]}"; do
            grep -q "\.\./$top/" "$folder/CMakeLists.txt" && changed[$folder]=1
        done
    done
    for folder in "${!changed[@]}"; do
        [ -f "$folder/CMakeLists.txt" ] && echo "$folder"
    done | sort | paste -sd';' -
}

# The release plan of this pipeline (tools/mod_release.py plan): every job makes it again from
# the same commit and settings, so they all agree. Nothing to release: an empty list.
release_plan() {
    [ -f "$out/release.json" ] || python3 tools/mod_release.py plan > "$out/release.log"
    cat "$out/release.log" 2> /dev/null || true
}

# The releases of one kind (native, script) in the plan: "id folder version tag" per line.
releases_of() {
    python3 - "$out/release.json" "$1" <<'PY'
import json, sys
# Windows' Python ends lines with \r\n: bash would keep the \r as part of the tag.
sys.stdout.reconfigure(newline="\n")
plan = json.load(open(sys.argv[1]))
for r in plan["releases"]:
    if r["type"] == sys.argv[2]:
        print(r["id"], r["folder"], r["version"], r["tag"])
PY
}

# The run that owns a release's draft (github_release.py --owner): this commit and pipeline. A
# newer run takes the draft over, so two runs never mix their files.
owner() { echo "$(git rev-parse HEAD)/${CI_PIPELINE_NUMBER:-0}"; }

releasing() { [ -s "$out/release.json" ] && [ "$(python3 -c 'import json,sys; print(len(json.load(open(sys.argv[1]))["releases"]))' "$out/release.json")" -gt 0 ]; }
dry_run() { [ "${DRY_RUN:-false}" = true ]; }
release_pipeline() { [ "$event" = tag ] || [ -n "${RELEASE:-}" ]; }

# --- checks ---

job_lint() {
    setup_pixi
    touches '.crow/*' '*/openrac-mod.json' 'CMakeLists.txt' || { say "nothing to lint changed: not needed"; return 0; }
    say "shellcheck"
    shellcheck -x .crow/scripts/*.sh
    say "every native mod is in CMakeLists.txt"
    local folder missing=0
    for folder in */; do
        folder=${folder%/}
        [ -f "$folder/openrac-mod.json" ] || continue
        grep -q '"type": *"script"' "$folder/openrac-mod.json" && continue
        grep -qx "openrac_mod_folder($folder)" CMakeLists.txt || { echo "$folder is not in CMakeLists.txt" >&2; missing=1; }
    done
    [ "$missing" = 0 ]
    say "every mod and its version"
    for folder in */openrac-mod.json; do
        python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); print(d["id"], d["version"])' "$folder"
    done
}

job_tools() {
    setup_pixi index
    touches 'index/*' 'tools/*' 'trust/*' 'pixi.*' '.crow/tools.yaml' '.crow/scripts/*' \
        || { say "no index tool changed: not needed"; return 0; }
    say "unit tests"
    python3 -m unittest discover -b -s tools/tests
    say "the fixture index, offline"
    python3 tools/build_index.py --check --offline tools/tests/fixtures/github
    # The live check reads every listed mod's releases on GitHub: only when the index or its
    # tools change. A token (a read-only one: it may reach a batch's code) lifts GitHub's limit.
    if touches 'index/*' 'tools/*' 'trust/*'; then
        say "the index, live"
        GITHUB_TOKEN=${GITHUB_READ_TOKEN:-} python3 tools/build_index.py --check
    fi
}

# The SDK of sdk.lock (or its dev_ref), for -DOPENRAC_SDK.
sdk_dir() { python3 tools/dev_sdk.py; }

# Configure, build, test and package the mods FOLDERS (empty: all) for one platform into dist/.
build_platform() {
    local name=$1 build=$2 tests=$3 folders=$4
    shift 4
    say "configure $name"
    local try
    for try in 1 2 3; do
        cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DOPENRAC_SDK=$SDK" \
            "-DOPENRAC_MODS=$folders" "$@" > "$out/configure-$name.log" 2>&1 && break
        tail -n 40 "$out/configure-$name.log" >&2
        # The mods' libraries come from the network (FetchContent), which does not retry.
        [ "$try" = 3 ] && { echo "configure failed three times" >&2; exit 1; }
        sleep $((try * 20))
    done
    say "build $name"
    cmake --build "$build" --parallel
    if [ "$tests" = true ]; then
        say "test $name"
        # One by one (some tests share a folder), then the tests labelled "parallel" at once.
        ctest --test-dir "$build" --output-on-failure --no-tests=ignore -LE parallel
        ctest --test-dir "$build" --output-on-failure --no-tests=ignore -L parallel --parallel "$(cpus)"
    else
        echo "$name: tests do not run on this machine"
    fi
    say "package $name"
    compgen -G "$build/package/*" > /dev/null || { echo "$name: nothing was built" >&2; exit 1; }
    python3 "$SDK/tools/package_mod.py" "$build"/package/* -o dist
    local zip
    for zip in dist/*.zip; do
        case $zip in
            *-"$name".zip | *-macos-*.zip) ;;
            *) echo "$zip is not for $name" >&2; exit 1 ;;
        esac
    done
}

# A Linux library may need only what Ubuntu 22.04 has: glibc 2.35 and libstdc++ of GCC 12.
check_linux_floor() {
    local so bad=0 glibc glibcxx
    while IFS= read -r so; do
        glibc=$(objdump -T "$so" | { grep -o 'GLIBC_[0-9.]*' || true; } | sort -uV | tail -1)
        glibcxx=$(objdump -T "$so" | { grep -o 'GLIBCXX_[0-9.]*' || true; } | sort -uV | tail -1)
        echo "$(basename "$so"): ${glibc:-no glibc} ${glibcxx:-no libstdc++}"
        if [ -n "$glibc" ] && [ "$(printf '%s\n' GLIBC_2.35 "$glibc" | sort -V | tail -1)" != GLIBC_2.35 ]; then bad=1; fi
        if [ -n "$glibcxx" ] && [ "$(printf '%s\n' GLIBCXX_3.4.30 "$glibcxx" | sort -V | tail -1)" != GLIBCXX_3.4.30 ]; then bad=1; fi
    done < <(find "$1/package" -name '*.so')
    [ "$bad" = 0 ] || { echo "a library needs a newer glibc or libstdc++ than Ubuntu 22.04 has" >&2; exit 1; }
}

# Each release's archive of this system on its draft (never on a published release).
upload_system() {
    releasing || return 0
    local id folder version tag zip
    while read -r id folder version tag; do
        compgen -G "dist/$id-$version-*.zip" > /dev/null || { echo "no archive of $id $version was built" >&2; exit 1; }
        if dry_run; then
            echo "dry run: $tag would get $(cd dist && echo "$id-$version"-*.zip)"
            continue
        fi
        [ "$(gh_release state "$tag")" != published ] || { echo "$tag is published already: not changed"; continue; }
        gh_release draft "$tag" --title "$tag" --owner "$(owner)"
        gh_release upload "$tag" dist/"$id-$version"-*.zip --owner "$(owner)"
        : "$folder"
    done < <(releases_of "$1")
}

job_build() {
    local system=$arg folders=""
    # Android has its own tools (pixi.toml); every other system the default ones.
    if [ "$system" = android_arm64 ]; then setup_pixi android; else setup_pixi; fi
    if release_pipeline; then
        release_plan
        releasing || { say "no release in this run"; return 0; }
        folders=$(releases_of native | awk '{ print $2 }' | paste -sd';' -)
        [ -n "$folders" ] || { say "the release has no native mod"; return 0; }
        { dry_run || [ -n "${GITHUB_APP_ID:-}" ]; } || { echo "a release needs the secrets github_app_id and github_app_key" >&2; exit 1; }
    else
        # A batch builds and tests only the native mods it changed, and those that use them.
        folders=$(batch_mods)
        if [ -z "$folders" ]; then
            say "no native mod changed: not needed"
            return 0
        elif [ "$folders" = all ]; then
            folders=""
        else
            say "only the changed mods and those that use them: $folders"
        fi
    fi
    rm -rf dist build-*
    case $system in
        linux_x86_64)
            SDK=$(sdk_dir)
            build_platform linux-x86_64 build-linux true "$folders"
            check_linux_floor build-linux
            ;;
        android_arm64)
            setup_android_sdk
            SDK=$(sdk_dir)
            # The NDK's compiler; nothing of the Linux one.
            unset CFLAGS CXXFLAGS LDFLAGS CPPFLAGS
            build_platform android-arm64 build-android false "$folders" \
                "-DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
                -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28
            ;;
        windows_x86_64)
            setup_system_compiler
            msvc_environment
            SDK=$(sdk_dir)
            build_platform windows-x86_64 build-windows true "$folders" -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl
            ;;
        macos)
            setup_system_compiler
            SDK=$(sdk_dir)
            # Apple's own compilers, for both kinds of Mac, from this Apple silicon machine.
            export CC=/usr/bin/clang CXX=/usr/bin/clang++
            build_platform macos-arm64 build-macos-arm64 true "$folders" \
                -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
            # Intel's tests run under Rosetta when the machine has it.
            local rosetta=false
            if arch -x86_64 /usr/bin/true 2> /dev/null; then rosetta=true; fi
            build_platform macos-x86_64 build-macos-x86_64 "$rosetta" "$folders" \
                -DCMAKE_OSX_ARCHITECTURES=x86_64 -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
            ;;
        *) echo "unknown system $system" >&2; exit 1 ;;
    esac
    ls -l dist
    upload_system native
}

job_scripts() {
    local folders=()
    setup_pixi
    if release_pipeline; then
        release_plan
        releasing || { say "no release in this run"; return 0; }
        mapfile -t folders < <(releases_of script | awk '{ print $2 }')
        [ ${#folders[@]} -gt 0 ] || { say "the release has no script mod"; return 0; }
    else
        touches '*/openrac-mod.json' '*.luau' '*/scripts/*' '.crow/scripts.yaml' || { say "no script mod changed: not needed"; return 0; }
        local manifest
        for manifest in */openrac-mod.json; do
            grep -q '"type": *"script"' "$manifest" && folders+=("$(dirname "$manifest")")
        done
    fi
    rm -rf dist
    SDK=$(sdk_dir)
    say "package ${folders[*]}"
    python3 "$SDK/tools/package_mod.py" "${folders[@]}" -o dist
    ls -l dist
    upload_system script
}

# The Archipelago world: packed, Archipelago's own checks on the zip and the world's tests on the
# folder, inside Archipelago at a fixed version, and 100 seeds generated with random options.
job_apworld() {
    local python=$arg archipelago=0.6.8 commit=
    # First the small environment: git and Python for the checks below. Its git also lets pixi
    # fetch the world's git dependency (kivymd) into the Archipelago environment.
    setup_pixi index
    if release_pipeline; then
        release_plan
        grep -q '"id": "archipelago"' "$out/release.json" || { say "no Archipelago release in this run"; return 0; }
    elif ! touches 'archipelago/*' 'item-randomizer/src/*' '.crow/apworld.yaml' '.crow/scripts/*' 'pixi.*'; then
        say "the Archipelago world did not change: not needed"
        return 0
    fi
    setup_pixi "ap$python"
    rm -rf dist ap players seeds && mkdir -p dist players seeds
    say "pack"
    python archipelago/tools/pack_apworld.py archipelago/apworld/rac1 dist/rac1.apworld
    say "Archipelago $archipelago"
    retry git clone --quiet --depth 1 --branch "$archipelago" https://github.com/ArchipelagoMW/Archipelago.git ap
    commit=$(git -C ap rev-parse HEAD)
    echo "Archipelago $archipelago is $commit"
    export SKIP_REQUIREMENTS_UPDATE=1
    cp dist/rac1.apworld ap/worlds/
    (cd ap && AP_TEST_WORLDS=rac1 python -m pytest test/general -q)
    rm ap/worlds/rac1.apworld && cp -r archipelago/apworld/rac1 ap/worlds/rac1
    (cd ap && python -m pytest worlds/rac1 -q)
    say "100 seeds with random options"
    printf '%s\n' 'name: Rac{number}' 'game: Ratchet & Clank' 'Ratchet & Clank:' \
        '  vendor_logic: random' '  shuffle_gadgets: random' '  shuffle_weapons: random' \
        '  shuffle_vendor: random' '  shuffle_gold_bolts: random' '  shuffle_infobots: random' \
        '  starting_weapons: random' '  start_in_new_game_plus: random' '  shuffle_gold_weapons: random' > players/rac.yaml
    # Seed 1 alone (Archipelago writes its host.yaml on the first run), then the rest at once.
    # shellcheck disable=SC2016 # $1 is the inner bash's
    local generate='cd ap && python Generate.py --player_files_path ../players --outputpath ../seeds --seed "$1" --skip_output > /dev/null'
    bash -c "$generate" _ 1
    seq 2 100 | xargs -P "$(cpus)" -I{} bash -c "$generate" _ {}
    # The release carries the world packed on the newest Python.
    if [ "$python" = 313 ] && releasing && grep -q '"id": "archipelago"' "$out/release.json"; then
        local tag
        tag=$(python3 -c 'import json,sys; print(next(r["tag"] for r in json.load(open(sys.argv[1]))["releases"] if r["id"] == "archipelago"))' "$out/release.json")
        if dry_run; then
            echo "dry run: $tag would get rac1.apworld"
        elif [ "$(gh_release state "$tag")" != published ]; then
            gh_release draft "$tag" --title "$tag" --owner "$(owner)"
            gh_release upload "$tag" dist/rac1.apworld --owner "$(owner)"
        fi
    fi
}

# --- releases ---

# TAG on SHA on Forgejo, then on GitHub: the push mirror brings it (and deletes any tag Forgejo
# lacks, so GitHub never gets one first). A tag already on another commit stops the release.
tag_both() {
    local tag=$1 sha=$2 repo there
    repo=$(forge_repo)
    there=$(forge git ls-remote "$repo" "refs/tags/$tag" | cut -f1)
    if [ -z "$there" ]; then
        forge git push -q "$repo" "$sha:refs/tags/$tag"
    elif [ "$there" != "$sha" ] && [ "$(forge git ls-remote "$repo" "refs/tags/$tag^{}" | cut -f1)" != "$sha" ]; then
        echo "$tag is on $there already, not on $sha" >&2; exit 1
    fi
    forge mirror-sync
    gh_release wait-tag "$tag" "$sha"
}

# Every planned release: its draft checked to hold each system's archive, the platforms joined in
# <id>-<version>.zip, SHA256SUMS over them all, the tag on Forgejo and GitHub, then published.
job_release_publish() {
    setup_pixi
    release_plan
    releasing || { say "no release in this run"; return 0; }
    dry_run || : "${FORGEJO_REPO_TOKEN:?the secret forgejo_repo_token is missing}" "${GITHUB_APP_ID:?the secret github_app_id is missing}"
    SDK=$(sdk_dir)
    local id folder version tag kind sha state name want have dir latest
    sha=$(git rev-parse HEAD)
    while read -r id folder version tag kind; do
        say "$tag"
        if dry_run; then
            echo "dry run: $tag would hold:"
            python3 tools/mod_release.py expect "$id" | sed 's/^/  /'
            continue
        fi
        state=$(gh_release state "$tag")
        if [ "$state" = published ]; then
            echo "$tag is published already: nothing to do"
            continue
        fi
        [ "$state" = draft ] || { echo "$tag has no draft: its builds uploaded nothing" >&2; exit 1; }
        # Stops here when a newer run took the draft over.
        gh_release draft "$tag" --owner "$(owner)"
        dir=$out/release/$id && rm -rf "$dir" && mkdir -p "$dir"
        gh_release assets "$tag" > "$dir/assets.txt"
        mapfile -t want < <(python3 tools/mod_release.py expect "$id")
        # The builds' own files must all be there; the joined archive and the sums come here.
        for name in "${want[@]}"; do
            [ "$name" = SHA256SUMS ] && continue
            [ "$kind" = native ] && [ "$name" = "$id-$version.zip" ] && continue
            grep -qxF "$name" "$dir/assets.txt" || { echo "$tag has no $name: nothing published" >&2; exit 1; }
        done
        while IFS= read -r have; do
            [[ $have == *.part ]] && continue
            printf '%s\n' "${want[@]}" | grep -qxF "$have" \
                || { echo "$tag holds $have, which this release does not make: remove it from the draft by hand" >&2; exit 1; }
        done < "$dir/assets.txt"
        for name in "${want[@]}"; do
            [ "$name" = SHA256SUMS ] && continue
            [ "$kind" = native ] && [ "$name" = "$id-$version.zip" ] && continue
            gh_release file "$tag" "$name" "$dir/$name"
        done
        if [ "$kind" = native ]; then
            python3 "$SDK/tools/package_mod.py" --merge "$dir/$id-$version"-*.zip -o "$dir/$id-$version.zip"
            gh_release upload "$tag" "$dir/$id-$version.zip" --owner "$(owner)"
        fi
        (cd "$dir" && for name in "${want[@]}"; do [ "$name" = SHA256SUMS ] || sha256_of "$name" | sed "s|\$|  $name|"; done) > "$dir/SHA256SUMS"
        cat "$dir/SHA256SUMS"
        gh_release upload "$tag" "$dir/SHA256SUMS" --owner "$(owner)"
        python3 tools/mod_release.py notes "$id" "$version" "$sha" > "$dir/notes.md"
        tag_both "$tag" "$sha"
        # A pre-release version (X.Y.Z-beta.1) never becomes the repository's latest release.
        if [[ $version == *-* ]]; then latest=--prerelease; else latest=--latest; fi
        gh_release publish "$tag" "$latest" --title "$tag" --notes-file "$dir/notes.md" --owner "$(owner)"
        say "published https://github.com/OpenRAC/openrac-mods/releases/tag/$tag"
        : "$folder"
    done < <(python3 -c '
import json, sys
for r in json.load(open(sys.argv[1]))["releases"]:
    print(r["id"], r["folder"], r["version"], r["tag"], r["type"])' "$out/release.json")
}

# --- the index ---

# index.json from the mods and index/, with no secrets: a read-only token lifts GitHub's limit.
# Always master's newest commit: a release's tag may be older, and the index must not go back.
job_index_build() {
    setup_pixi index
    say "master's newest commit"
    : "${FORGEJO_REPO_TOKEN:?the secret forgejo_repo_token is missing}"
    retry forge git fetch -q --depth=1 "$(forge_repo)" +refs/heads/master:refs/remotes/origin/master
    git checkout -q -f --detach refs/remotes/origin/master
    git log -1 --format='%h %s'
    say "unit tests"
    python3 -m unittest discover -b -s tools/tests
    say "build the index"
    rm -rf out
    GITHUB_TOKEN=${GITHUB_READ_TOKEN:-} python3 tools/build_index.py --out out
}

# The pictures, with no network while vips reads them: unshare where the machine allows it.
job_index_media() {
    setup_pixi index
    if unshare -rn true 2> /dev/null; then
        unshare -rn env HOME="$HOME" PATH="$PATH" python3 tools/media.py process out
    else
        echo "this machine cannot take the network away (unshare): the pictures are made with it" >&2
        python3 tools/media.py process out
    fi
    cat out/media-report.json
}

# Checked, signed with minisign (py-minisign), published on the `index` pre-release on GitHub.
job_index_publish() {
    setup_pixi index
    : "${MINISIGN_KEY:?the secret mod_index_minisign_key is missing}" "${GITHUB_APP_ID:?the secret github_app_id is missing}"
    python3 tools/publish_index.py out
}

# The review and held issues of the build, on GitHub.
job_index_issues() {
    setup_pixi index
    : "${FORGEJO_REPO_TOKEN:?the secret forgejo_repo_token is missing}" "${GITHUB_APP_ID:?the secret github_app_id is missing}"
    export BOT_FORGE=1
    export GITHUB_TOKEN=${GITHUB_READ_TOKEN:-}
    python3 tools/submit_bot.py review --file out/review.json
    python3 tools/submit_bot.py held --file out/held.json
}

# One GitHub Discussion per listed mod; their numbers are pushed to master on Forgejo.
job_index_discussions() {
    setup_pixi index
    : "${FORGEJO_REPO_TOKEN:?the secret forgejo_repo_token is missing}"
    python3 tools/forge_issues.py discussions out/index.json out/maps.json
}

# A failed index build opens (or adds to) the index-broken issue; the next good one closes it.
job_index_broken() {
    setup_pixi index
    python3 tools/forge_issues.py broken "${CI_PIPELINE_URL:-}"
}

job_index_fixed() {
    setup_pixi index
    python3 tools/forge_issues.py fixed "${CI_PIPELINE_URL:-}"
}

# --- the listing bot ---

# The issue forms (submit, remove, revoke) and maintainers' labels (approved, cleared, revoke):
# ISSUE=N for one issue, else every open issue changed since the bot last answered it.
job_bot() {
    setup_pixi index
    : "${FORGEJO_REPO_TOKEN:?the secret forgejo_repo_token is missing}" "${GITHUB_APP_ID:?the secret github_app_id is missing}"
    python3 tools/forge_issues.py bot ${ISSUE:+--issue "$ISSUE"}
}

case $job in
    lint) job_lint ;;
    tools) job_tools ;;
    build) job_build ;;
    scripts) job_scripts ;;
    apworld) job_apworld ;;
    release-publish) job_release_publish ;;
    index-build) job_index_build ;;
    index-media) job_index_media ;;
    index-publish) job_index_publish ;;
    index-issues) job_index_issues ;;
    index-discussions) job_index_discussions ;;
    index-broken) job_index_broken ;;
    index-fixed) job_index_fixed ;;
    bot) job_bot ;;
    *) echo "unknown job $job" >&2; exit 1 ;;
esac
