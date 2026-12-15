#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
#
# What the Crow scripts share (ci.sh): the checkout, pinned tool versions and checked downloads.
# Sourced, never run. Each Crow step is a new shell, so what one step learns goes to
# .crow-out/env.sh (remember) and the next step reads it back. Most of it is OpenRAC's
# .crow/scripts/lib.sh: keep the shared parts alike.
# shellcheck disable=SC2034


# The clone step may run as another user than the build steps, and git refuses such a checkout.
# For this process only: nothing goes into the agent user's git config.
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=safe.directory GIT_CONFIG_VALUE_0='*'
# The checkout, from this file's place: git comes from pixi, which is not there yet.
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
out=$root/.crow-out
mkdir -p "$out"
touch "$out/env.sh"
# shellcheck source=/dev/null
. "$out/env.sh"
cd "$root" || exit 1

# Downloads and ccache kept between runs on the agent's own disk (.crow/README.md, Caches): a
# folder the owner mounts into the containers at /ci-cache, or /var/cache/openrac-ci on a local
# agent, else the agent user's own cache folder (a local agent: not a container, whose home goes
# with it). Without one they stay in the workspace and go with it.
host_dirs=(/ci-cache /var/cache/openrac-ci)
# Windows containers: Git's bash puts / in Git's own folder, so the mount is C:\ci-cache.
[[ $(uname -s) != MINGW* && $(uname -s) != MSYS* ]] || host_dirs=(/c/ci-cache "${host_dirs[@]:1}")
# A throwaway VM (Crow's hyperv and tart backends) keeps nothing either: its runner's cache server
# does (pixi_tar_server). OPENRAC_THROWAWAY_VM=true or false overrides the check.
throwaway_vm() {
    case ${OPENRAC_THROWAWAY_VM:-} in true) return 0 ;; false) return 1 ;; esac
    case $(uname -s) in
        Darwin) [ "$(sysctl -n kern.hv_vmm_present 2> /dev/null)" = 1 ] ;;
        MINGW* | MSYS*) reg query 'HKLM\SOFTWARE\Microsoft\Virtual Machine\Guest\Parameters' > /dev/null 2>&1 ;;
        *) return 1 ;;
    esac
}
if [ ! -e /.dockerenv ] && [ ! -e /run/.containerenv ] && ! throwaway_vm; then
    # The user's real home: Crow's local backend sets HOME to a folder that goes with the run.
    user_home=$(eval echo "~$(id -un)" 2> /dev/null || true)
    if [ -d "$user_home" ]; then
        host_dirs+=("$user_home/.cache/openrac-ci")
        mkdir -p "${host_dirs[${#host_dirs[@]} - 1]}" 2> /dev/null || true
    fi
    unset user_home
fi
host_cache=false
for dir in "${host_dirs[@]}"; do
    if [ -d "$dir" ] && [ -w "$dir" ]; then
        cache=$dir/openrac-mods
        host_cache=true
        break
    fi
done
[ "$host_cache" = true ] || cache=$root/.crow-cache
mkdir -p "$cache"
unset dir host_dirs

# pixi, which installs every tool the jobs need at the versions pixi.lock pins (setup_pixi), each
# archive checked against its SHA-256.
pixi_version=0.86.0
# The NDK, pinned here instead of a runner's newest (sdkmanager checks its SHA-1).
ndk_version=29.0.14206865
cmdline_tools=commandlinetools-linux-17093898_latest.zip
cmdline_tools_sha1=004febf4fc1c08a429c3a8bb9811ce5b48c69652

# --- the log ---

# A line that stands out in the log: the time, then what starts.
say() { printf '\n== %s  %s\n' "$(date -u +%H:%M:%S)" "$*"; }

# The machine's CPU count, for tests run at once.
cpus() { nproc 2> /dev/null || sysctl -n hw.ncpu 2> /dev/null || echo 4; }

# Files removed when the step ends, however it ends.
cleanup_paths=()
on_exit_remove() { cleanup_paths+=("$@"); }
cleanup_pids=()

# The step's last line says how it ended. A failure names the command and line, and shows the
# free disk and memory, the usual causes on an agent.
step_started=$(date +%s) failed_command='' failed_at=''
step_ended() {
    local status=$1 took
    took=$(( $(date +%s) - step_started ))
    [ ${#cleanup_pids[@]} -eq 0 ] || kill "${cleanup_pids[@]}" 2> /dev/null || true
    [ ${#cleanup_paths[@]} -eq 0 ] || rm -rf "${cleanup_paths[@]}"
    release_locks
    if [ "$status" = 0 ]; then
        printf '\n== %s  done in %dm %ds\n' "$(date -u +%H:%M:%S)" $((took / 60)) $((took % 60))
        return
    fi
    printf '\n== %s  FAILED (exit %s) after %dm %ds' "$(date -u +%H:%M:%S)" "$status" $((took / 60)) $((took % 60))
    if [ -z "$failed_command" ]; then printf '\n'; return; fi
    printf ': %s (%s)\n' "$failed_command" "$failed_at"
    df -h "$root" "$cache" 2> /dev/null | awk 'NR == 1 || !seen[$0]++' || true
    case $(uname -s) in
        Linux) free -m 2> /dev/null | head -2 || true ;;
        Darwin) vm_stat 2> /dev/null | head -4 || true ;;
    esac
}
set -o errtrace
trap 'failed_command=$BASH_COMMAND failed_at="${BASH_SOURCE[0]##*/}:$LINENO"' ERR
trap 'step_ended $?' EXIT

# A network command, tried three times, 10 and 30 seconds apart.
retry() {
    local wait
    for wait in 10 30; do
        "$@" && return 0
        echo "failed, again in ${wait}s: $*" >&2
        sleep "$wait"
    done
    "$@" && return 0
    echo "failed three times: $*" >&2
    return 1
}

# --- locks ---

# Runs of one agent may share the cache at the same time: one at a time fills it. flock where
# there is one (Linux), else a lock folder that names its host, process and start (macOS,
# Windows); a folder left by a process that is gone is taken over.
held_locks=()
lock() {
    local name=$1 dir host pid since now
    # exec {fd}> needs bash 4.1; ci.sh may still be on macOS's 3.2 here.
    if command -v flock > /dev/null && (( BASH_VERSINFO[0] * 100 + BASH_VERSINFO[1] >= 401 )); then
        exec {fd}> "$cache/.$name.lock"
        flock "$fd"
        held_locks+=("fd:$fd")
        return
    fi
    dir=$cache/.$name.lock.d
    until mkdir "$dir" 2> /dev/null; do
        # A process is checked only on its own host: containers sharing the cache folder (Windows'
        # docker backend) do not see each other's processes, so another host's folder is taken
        # over only once it is two hours old (a run that died).
        host='' pid='' since=''
        read -r host pid since 2> /dev/null < "$dir/pid" || true
        now=$(date +%s)
        if { [ "$host" = "$HOSTNAME" ] && [ -n "$pid" ] && ! kill -0 "$pid" 2> /dev/null; } \
            || { [[ $since =~ ^[0-9]+$ ]] && [ $((now - since)) -gt 7200 ]; }; then
            echo "taking over $name's lock from process ${pid:-?} on ${host:-?}, which is gone"
            rm -rf "$dir"
            continue
        fi
        sleep 2
    done
    printf '%s %s %s\n' "$HOSTNAME" $$ "$(date +%s)" > "$dir/pid"
    held_locks+=("dir:$dir")
}

unlock() {
    local last=$(( ${#held_locks[@]} - 1 )) held
    [ "$last" -ge 0 ] || return 0
    held=${held_locks[$last]}
    unset "held_locks[$last]"
    case $held in
        fd:*) eval "exec ${held#fd:}>&-" ;;
        dir:*) rm -rf "${held#dir:}" ;;
    esac
}

release_locks() {
    while [ ${#held_locks[@]} -gt 0 ]; do unlock; done
}

lock_cache() { lock cache; }
unlock_cache() { unlock; }


remember() {
    printf 'export %s=%q\n' "$1" "$2" >> "$out/env.sh"
    export "$1=$2"
}


# macOS has shasum and no sha256sum.
sha256_of() {
    if command -v sha256sum > /dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}

# A download, retried, then checked against its SHA-256 before anything reads it.
fetch() {
    local url=$1 file=$2 sha256=$3 got
    curl -sSfL --retry 5 --retry-delay 5 --connect-timeout 20 -o "$file" "$url"
    got=$(sha256_of "$file")
    [ "$got" = "$sha256" ] || { echo "$url: the SHA-256 is $got, not $sha256" >&2; exit 1; }
}

# The tools of one pixi environment (pixi.toml: default, android, index, ap311 or ap313), from
# pixi.lock, the same on every agent: local, Docker or Podman, Linux, macOS or Windows. pixi keeps
# them in the cache folder, one folder per pixi.lock, so the next run starts at once; the three
# newest stay. Nothing is installed on the machine itself.
setup_pixi() {
    local environment=${1:-default} asset sha256 exe=pixi dir envs key
    say "tools from pixi.lock ($environment)"
    case "$(uname -s)-$(uname -m)" in
        Linux-x86_64) asset=pixi-x86_64-unknown-linux-musl.tar.gz
            sha256=2cc953162d7e5d2023d2063743c7c7a1a1f3230d603e25203943246309803479 ;;
        Darwin-arm64) asset=pixi-aarch64-apple-darwin.tar.gz
            sha256=ea7b162dc8be92d8d7aa104cf8e4a8f53864535dc4c06f9c00d8ae302012414f ;;
        MINGW*-x86_64 | MSYS*-x86_64) asset=pixi-x86_64-pc-windows-msvc.zip exe=pixi.exe
            sha256=55da369cbc62518294ac73b182edf7f80ac55d9742e87a90ea6166572d61770c ;;
        *) echo "pixi.toml has no environment for $(uname -sm)" >&2; exit 1 ;;
    esac
    bootstrap_download_tools
    export PIXI_NO_TELEMETRY=1 PIXI_HOME=$cache/pixi-home PIXI_CACHE_DIR=$cache/rattler
    dir=$cache/pixi-$pixi_version
    key=$(sha256_of pixi.lock | cut -c1-16)
    envs=$cache/pixi-envs/$key
    lock_cache
    if [ ! -x "$dir/$exe" ]; then
        mkdir -p "$dir"
        fetch "https://github.com/prefix-dev/pixi/releases/download/v$pixi_version/$asset" "$dir/$asset" "$sha256"
        case $asset in
            # Windows' own tar (bsdtar) reads zip files; Git for Windows has no unzip.
            *.zip) (cd "$dir" && "$(cygpath -u "$SYSTEMROOT")/System32/tar.exe" -xf "$asset") ;;
            *) (cd "$dir" && tar -xzf "$asset") ;;
        esac
        rm "$dir/$asset"
    fi
    mkdir -p "$PIXI_HOME" "$envs"
    local native=$envs
    # pixi reads Windows paths (C:/...) in its config; Git for Windows' bash gives /c/....
    if command -v cygpath > /dev/null; then native=$(cygpath -m "$envs"); fi
    printf 'detached-environments = "%s"\n' "$native" > "$PIXI_HOME/config.toml"
    local log=$out/pixi-install.log server="" tar_name="" restored=false
    # A VM keeps no cache folder: its runner's cache server (GATEWAY:8780) keeps the environment
    # as a tar, one per pixi.lock, environment and folder, so the next VM unpacks it.
    if [ "$host_cache" != true ] && [ -z "$(ls -A "$envs")" ]; then
        server=$(pixi_tar_server)
        tar_name=mods-$(uname -s | cut -d_ -f1)-$( { cat pixi.lock; echo "$environment $native"; } | sha256_of - | cut -c1-16).tar
        if [ -n "$server" ] && curl -sSf -m 600 -o "$out/pixi-env.tar" "$server/pixi/$tar_name" 2> /dev/null; then
            if tar -xf "$out/pixi-env.tar" -C "$envs"; then
                restored=true
                echo "pixi environment from $server"
            else
                rm -rf "${envs:?}"/*
            fi
        fi
        rm -f "$out/pixi-env.tar"
    fi
    if ! "$dir/$exe" install --locked --quiet -e "$environment" 2> "$log"; then
        cat "$log" >&2
        if grep -q "not up-to-date" "$log"; then
            echo "pixi.lock does not match pixi.toml: run \`pixi lock\` and commit pixi.lock." >&2
            exit 1
        fi
        # Only a download is worth trying again.
        if ! grep -qiE "download|request|connect|timed out|network" "$log" \
            || ! retry "$dir/$exe" install --locked --quiet -e "$environment"; then
            echo "pixi could not install pixi.lock's packages (above)." >&2
            exit 1
        fi
    fi
    # A job killed while pixi linked files can leave a package listed as installed with files
    # missing. pixi install trusts its list; pixi reinstall puts them back. A cache must never fail
    # a job. Twice: a damaged Python goes back first, then it checks the rest.
    local broken env packages round
    for round in 1 2; do
        broken=$(pixi_missing "$dir/$exe") || broken=""
        [ -n "$broken" ] || break
        # One line per environment: the packages, then pixi's own messages only when it fails.
        while read -r env packages; do
            echo "pixi environment $env: files missing, installing again: $packages"
            # shellcheck disable=SC2086 # one word per package
            "$dir/$exe" reinstall --locked --quiet -e "$env" $packages > "$log" 2>&1 \
                || { cat "$log" >&2; echo "pixi could not install $packages again." >&2; exit 1; }
        done <<< "$broken"
    done
    touch "$envs"
    # A pull request only reads the server.
    if [ -n "$server" ] && [ "$restored" = false ] && [ "${CI_PIPELINE_EVENT:-}" != pull_request ]; then
        if tar -cf "$out/pixi-env.tar" -C "$envs" . \
            && curl -sSf -m 1800 -T "$out/pixi-env.tar" "$server/pixi/$tar_name" > /dev/null; then
            echo "pixi environment saved to $server"
        else
            echo "pixi environment not saved to $server (only the next VM's install is slower)"
        fi
        rm -f "$out/pixi-env.tar"
    fi
    # Environments of other pixi.locks beyond the three newest, unused for a week.
    # shellcheck disable=SC2012
    ls -dt "$cache"/pixi-envs/*/ 2> /dev/null | tail -n +4 | while IFS= read -r old; do
        [ -z "$(find "$old" -maxdepth 0 -mtime +7)" ] || rm -rf "$old"
    done
    unlock_cache
    "$dir/$exe" shell-hook --locked --no-completions --shell bash -e "$environment" > "$out/pixi-env.sh"
    if [[ $(uname -s) == MINGW* || $(uname -s) == MSYS* ]]; then
        # Git for Windows' bash wants a PATH of its own form, which pixi may give in Windows'.
        # shellcheck disable=SC2016
        echo 'case $PATH in *\;*) PATH=$(cygpath -u -p "$PATH") ;; esac' >> "$out/pixi-env.sh"
    fi
    {
        printf 'export PIXI_NO_TELEMETRY=1 PIXI_HOME=%q PIXI_CACHE_DIR=%q\n' "$PIXI_HOME" "$PIXI_CACHE_DIR"
        printf '. %q\n' "$out/pixi-env.sh"
    } >> "$out/env.sh"
    # shellcheck source=/dev/null
    . "$out/pixi-env.sh"
    # pip and other tools' downloads go to the cache folder, never the agent user's home.
    remember PIP_CACHE_DIR "$cache/pip"
    remember XDG_CONFIG_HOME "$out/xdg/config"
    remember XDG_DATA_HOME "$out/xdg/data"
    case $(uname -s) in
        MINGW* | MSYS*)
            # Python on Windows is python.exe only; the scripts call python3.
            local prefix
            prefix=$(cygpath -u "$CONDA_PREFIX")
            [ -e "$prefix/python3.exe" ] || cp "$prefix/python.exe" "$prefix/python3.exe"
            ;;
    esac
}

# The packages of this checkout's pixi environments that miss a file they installed, one
# "ENVIRONMENT PACKAGE..." line per environment; nothing when all are whole. Only this checkout's
# environments: the cache may hold another checkout's, which pixi reinstall here cannot fix.
pixi_missing() {
    local prefix python
    "$1" info --json | sed -n 's/^ *"prefix": "\(.*\)",\{0,1\}$/\1/p' | while IFS= read -r prefix; do
        prefix=${prefix//\\\\/\\}
        if command -v cygpath > /dev/null; then prefix=$(cygpath -u "$prefix"); fi
        [ -d "$prefix/conda-meta" ] || continue
        python=$prefix/bin/python3
        [ -x "$python" ] || python=$prefix/python.exe
        # Its own Python is the one damaged: that goes back first, the rest on the next run.
        [ -x "$python" ] || { echo "$(basename "$prefix") python"; continue; }
        "$python" - "$prefix" << 'EOF'
import glob, json, os, sys
prefix = sys.argv[1]
broken = []
for meta in sorted(glob.glob(os.path.join(prefix, "conda-meta", "*.json"))):
    with open(meta, encoding="utf-8") as file:
        record = json.load(file)
    files = record.get("files") or [p["_path"] for p in record.get("paths_data", {}).get("paths", [])]
    if any(not os.path.lexists(os.path.join(prefix, f)) for f in files):
        broken.append(record["name"])
if broken:
    print(os.path.basename(os.path.normpath(prefix)), *broken)
EOF
    done
}

# curl and certificates to fetch pixi with. A plain Ubuntu image has neither; it is a throwaway
# container, so apt adds them there. Any other machine has them.
bootstrap_download_tools() {
    # The system's certificates too: pixi reads only those. A later step of the same workflow has
    # pixi's curl on PATH (env.sh) in a new container that has no certificates.
    if command -v curl > /dev/null \
        && { [ "$(uname -s)" != Linux ] || [ -s /etc/ssl/certs/ca-certificates.crt ] || [ -s /etc/pki/tls/certs/ca-bundle.crt ]; }; then
        return 0
    fi
    if [ "$(id -u)" = 0 ] && command -v apt-get > /dev/null; then
        DEBIAN_FRONTEND=noninteractive apt-get update -qq
        DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends curl ca-certificates > /dev/null
    else
        echo "missing on this machine: curl or the system's CA certificates" >&2
        exit 1
    fi
}

# What no package may carry. macOS: Xcode's Command Line Tools (the compiler and the SDK), from
# Apple's software update without a window, when the agent may use sudo. Windows: Visual Studio's
# C++ compiler and the Windows SDK, nothing else of Visual Studio, from Microsoft's installer
# without a window. Both stay on the machine (their own uninstallers remove them).
setup_system_compiler() {
    case $(uname -s) in
        Darwin)
            if ! xcrun --sdk macosx --show-sdk-path > /dev/null 2>&1; then
                say "installing Xcode's Command Line Tools (Apple's SDK)"
                sudo -n true 2> /dev/null || { echo "this agent's user may not use sudo: install the Command Line Tools by hand (xcode-select --install)" >&2; exit 1; }
                local marker=/tmp/.com.apple.dt.CommandLineTools.installondemand.in-progress label
                touch "$marker"
                label=$(softwareupdate -l 2> /dev/null | sed -n 's/^\* Label: \(Command Line Tools for Xcode-.*\)$/\1/p' | sort -V | tail -1)
                [ -n "$label" ] || { rm -f "$marker"; echo "softwareupdate offers no Command Line Tools: install them by hand (xcode-select --install)" >&2; exit 1; }
                sudo -n softwareupdate -i "$label"
                rm -f "$marker"
                xcrun --sdk macosx --show-sdk-path > /dev/null || { echo "the Command Line Tools installed, but have no macOS SDK" >&2; exit 1; }
            fi
            echo "Apple SDK: $(xcrun --sdk macosx --show-sdk-path)"
            ;;
        MINGW* | MSYS*)
            local installer rc=0
            if [ -z "$(msvc_path)" ]; then
                say "installing Visual Studio's C++ build tools and Windows SDK (nothing else)"
                installer=$out/vs_BuildTools.exe
                retry curl -sSfL -o "$installer" https://aka.ms/vs/17/release/vs_BuildTools.exe
                "$installer" --quiet --wait --norestart --nocache \
                    --add Microsoft.VisualStudio.Component.VC.Tools.x86.x64 \
                    --add Microsoft.VisualStudio.Component.Windows11SDK.22621 || rc=$?
                rm -f "$installer"
                # 3010: installed, a restart pending; the compiler works without it.
                if [ "$rc" != 0 ] && [ "$rc" != 3010 ]; then
                    echo "Visual Studio's build tools did not install (exit $rc)" >&2
                    exit 1
                fi
                [ -n "$(msvc_path)" ] || { echo "Visual Studio's build tools installed, but vswhere does not find them" >&2; exit 1; }
            fi
            echo "Visual Studio build tools: $(msvc_path)"
            ;;
    esac
}

# Where Visual Studio's C++ build tools and a Windows SDK are, or nothing.
msvc_path() {
    local vswhere="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
    [ -x "$vswhere" ] || return 0
    # Any Windows 10 or 11 SDK will do.
    compgen -G "/c/Program Files (x86)/Windows Kits/10/Include/10.*/um/windows.h" > /dev/null || return 0
    "$vswhere" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 \
        -property installationPath | tr -d '\r'
}


# The machine that runs the VM: its default gateway, seen from inside it.
vm_gateway() {
    case $(uname -s) in
        MINGW* | MSYS*) powershell -NoProfile -Command "(Get-NetRoute -DestinationPrefix '0.0.0.0/0' |
            Sort-Object RouteMetric | Select-Object -First 1).NextHop" | tr -d '\r' ;;
        Darwin) route -n get default | awk '/gateway:/ { print $2 }' ;;
        *) ip route show default | awk '{ print $3; exit }' ;;
    esac
}


# The cache server for a VM's tars (pixi environment, dev build): TAR_CACHE, else the ccache
# server's address, else the runner's usual one (http://GATEWAY:8780/cc). Empty when none answers.
pixi_tar_server() {
    local url=${CCACHE_REMOTE_STORAGE:-}
    if [ -z "${TAR_CACHE:-}" ]; then
        # Under the ccache path, which every runner's server takes (some only that path).
        url=${url%%|*}
        [[ $url == http://* ]] || url=http://GATEWAY:8780/cc
    fi
    TAR_CACHE=${TAR_CACHE:-$url} tar_cache_url
}

# The base address of a cache server for build preparation tars (tools/tar_cache.py), from
# TAR_CACHE with GATEWAY as in remote_cache; empty when none answers. Optional: without it the
# build makes everything itself.
tar_cache_url() {
    local url=${TAR_CACHE:-} gateway
    [ -n "$url" ] || return 0
    if [[ $url == *GATEWAY* ]]; then
        gateway=$(vm_gateway 2> /dev/null) || gateway=
        [ -n "$gateway" ] || return 0
        url=${url//GATEWAY/$gateway}
    fi
    [ "$(curl -s -o /dev/null -m 2 -w '%{http_code}' "$url/" || true)" = 000 ] || echo "$url"
}

# The Android SDK's command-line tools and the pinned NDK; Gradle fetches the platform and the
# build tools it names once the licences are accepted.
setup_android_sdk() {
    local sdk=$cache/android-sdk
    lock_cache
    if [ ! -x "$sdk/cmdline-tools/latest/bin/sdkmanager" ]; then
        curl -sSfL --retry 5 -o "$out/$cmdline_tools" "https://dl.google.com/android/repository/$cmdline_tools"
        echo "$cmdline_tools_sha1  $out/$cmdline_tools" | sha1sum -c - > /dev/null
        mkdir -p "$sdk/cmdline-tools"
        unzip -q "$out/$cmdline_tools" -d "$sdk/cmdline-tools"
        mv "$sdk/cmdline-tools/cmdline-tools" "$sdk/cmdline-tools/latest"
        rm "$out/$cmdline_tools"
    fi
    # Its notes that it is deprecated and that --licenses is no longer needed go; the licences
    # are still accepted for older command-line tools in a kept cache.
    yes | "$sdk/cmdline-tools/latest/bin/sdkmanager" --licenses > /dev/null 2>&1 || true
    "$sdk/cmdline-tools/latest/bin/sdkmanager" "platform-tools" "ndk;$ndk_version" 2>&1 > /dev/null \
        | { grep -v -e "sdkmanager) is deprecated" -e "is no longer needed" || true; } >&2
    remember ANDROID_HOME "$sdk"
    remember ANDROID_NDK_HOME "$sdk/ndk/$ndk_version"
    remember NDK_HOME "$sdk/ndk/$ndk_version"
    unlock_cache
}

# Visual Studio's compiler environment (vcvars64.bat) in this shell: cl, link and the SDK.
msvc_environment() {
    local vs line path name bat=$out/vcvars.bat skip=()
    vs=$(msvc_path)
    # `set` prints a value with line breaks (the PEM key github_app_key) one line at a time, and
    # reading it back would cut the value to its first line. cmd gets no such variables, so they stay.
    for name in $(compgen -e); do
        [[ ${!name} != *$'\n'* ]] || skip+=(-u "$name")
    done
    # A batch file of its own: quotes around a path with spaces, passed from bash to cmd /c, reach
    # cmd escaped (\"...\") and it reads them as part of the name.
    printf '@echo off\r\ncall "%s\\VC\\Auxiliary\\Build\\vcvars64.bat" > nul || exit /b 1\r\nset\r\n' \
        "$(cygpath -w "$vs")" > "$bat"
    while IFS= read -r line; do
        line=${line%$'\r'}
        case $line in
            PATH=* | Path=*)
                path=$(cygpath -p "${line#*=}")
                export PATH="$path:$PATH"
                ;;
            *=*) export "${line%%=*}=${line#*=}" 2> /dev/null || true ;;
        esac
    done < <(env "${skip[@]}" cmd //d //c "$(cygpath -w "$bat")")
    command -v cl > /dev/null || { echo "vcvars64.bat gave no cl.exe (Visual Studio: $vs)" >&2; exit 1; }
}
