#!/usr/bin/env bash
# Build the Windows release zip in a container, on x86-64 Linux or on an Apple Silicon Mac
# (docs/windows-cross-build-plan.md): the Windows twin of tools/release_build_linux.sh.
#
# WHY IT EXISTS. The Windows build already uses clang-cl and lld-link, which are cross
# compilers. What only a Windows PC had were Microsoft's C++ runtime and the Windows SDK;
# xwin downloads both from Microsoft's own package manifest. Running xwin is accepting
# Microsoft's licence for them, so this script asks for that explicitly
# (CZ_ACCEPT_MS_LICENSE=1) instead of passing --accept-license on its own.
#
#   1. what the build needs is present        6. ffmpeg, XMA only, LGPL (once)
#   2. tools/release_check.sh                 7. cz_runtime.exe, configured and built
#   3. ppc/, regenerated on this machine      8. its version, and the build string the
#   4. the toolchain: CRT, SDK, compiler-rt,     game's log will print
#      the MSVC runtime DLLs (once)           9. the zip: staged, checked, --smoke under
#   5. SDL2, libcurl, Vulkan, DXC, XenonUtils    Wine, in dist-wincross/
#
# Everything but step 3 runs in the container (tools/release/windows-cross/steps.sh), so
# the host needs only bash 3.2, git, Docker or podman, and the XenonRecomp it builds
# ppc/ with. The cache is a named volume (default cz-wincross), not a folder: a Mac's
# disk does not tell windows.h from Windows.h, and a volume is also much faster than a
# shared folder under Docker Desktop. `docker volume rm cz-wincross` forgets it all.
#
# The steps already done say so and return, so a rerun costs what changed: ccache keeps
# the runtime's objects. A progress page, thirdparty/wincross/progress.html, reloads by
# itself in a browser (tools/release/windows-cross/progress.sh).
#
# Wine runs the gates. Under Docker Desktop on a Mac the image runs through Rosetta; if
# Wine fails there, CZ_WINE=0 skips each Wine run with a line that says so. Wine is never
# the gate that matters: the zip has to start on a Windows PC before it is published.
#
# Usage:  tools/release_build_windows_cross.sh [--untagged] [release|probe]
#           --untagged   a trial build, before the tag exists; not for shipping
#           release      the zip (the default)
#           probe        the toolchain and dependency probes of the plan's phases 0 and 1,
#                        each copied to dist-wincross/ for a run on a Windows PC
#   CZ_ACCEPT_MS_LICENSE=1                                       required (see above)
#   XENON_ROOT / XENOS_ROOT / XLIVE_ROOT / XLIVE_LAUNCHER_ROOT   default ~/GithubRepo/<name>
#   CZ_GAME_ASSETS     an assets/ folder with the unpacked game, for a worktree that has none
#   CZ_WINE=0          skip the Wine runs
#   CZ_RUNTIME_CLEAN=1 clean the runtime's build directory first
#   CZ_CMAKE_ARGS      more options for the runtime's configure, split at spaces, such as
#                      -DCZ_PPC_PLAIN=OFF. The build tree remembers them: pass =ON to go back
#   CZ_WINCROSS_VOLUME the cache volume (default cz-wincross)
#   CZ_CONTAINER, CZ_CONTAINER_CPUS                              tools/release/container.sh
#
# Written for bash 3.2, which is what macOS has.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
HERE=$ROOT/tools/release/windows-cross
LOGS=$ROOT/thirdparty/wincross
IMAGE=${CZ_WINCROSS_IMAGE:-cz-wincross:1}
VOLUME=${CZ_WINCROSS_VOLUME:-cz-wincross}
LLVM_MAJOR=23
# shellcheck source=tools/release/container.sh
. "$ROOT/tools/release/container.sh"
# shellcheck source=tools/release/windows-cross/progress.sh
. "$HERE/progress.sh"

CHECK=()
MODE=release
for a in "$@"; do
    case $a in
        --untagged) CHECK=(--untagged) ;;
        release|probe) MODE=$a ;;
        *) sed -n '/^# Usage:/,/^# Written/p' "$0" | sed '$d; s/^# \{0,1\}//'; exit 2 ;;
    esac
done

echo "==> what the build needs"
[ "${CZ_ACCEPT_MS_LICENSE:-}" = 1 ] || cz_die "xwin downloads Microsoft's CRT and Windows SDK, under Microsoft's licence.
  Set CZ_ACCEPT_MS_LICENSE=1 to accept it and run this again."
XENON_ROOT=${XENON_ROOT:-$HOME/GithubRepo/XenonRecomp}
XENOS_ROOT=${XENOS_ROOT:-$HOME/GithubRepo/XenosRecomp}
XLIVE_ROOT=${XLIVE_ROOT:-$HOME/GithubRepo/XenonLive}
XLIVE_LAUNCHER_ROOT=${XLIVE_LAUNCHER_ROOT:-$HOME/GithubRepo/XenonLive_Launcher}
GAME_ASSETS=${CZ_GAME_ASSETS:-$ROOT/assets}
RECOMP=$XENON_ROOT/build/XenonRecomp/XenonRecomp
missing=0
# $1 = a file that must exist, $2 = how to get it
need() { [ -f "$1" ] || { echo "MISSING  $1"; echo "         $2"; missing=1; }; }
need "$XENON_ROOT/XenonUtils/CMakeLists.txt" "clone XenonRecomp with patches/ applied, or set XENON_ROOT"
need "$XENOS_ROOT/thirdparty/dxc-bin/bin/x64/dxcompiler.dll" "clone XenosRecomp, or set XENOS_ROOT"
need "$XLIVE_ROOT/client/CMakeLists.txt" "clone XenonLive, or set XLIVE_ROOT"
need "$XLIVE_LAUNCHER_ROOT/overlay/CMakeLists.txt" "clone XenonLive_Launcher, or set XLIVE_LAUNCHER_ROOT"
if [ $MODE = release ]; then
    need "$RECOMP" "build XenonRecomp for this machine (it writes ppc/), or set XENON_ROOT"
    need "$GAME_ASSETS/game/default.xex" "unpack the game: python3 tools/extract_stfs.py <package> -o assets/game (or set CZ_GAME_ASSETS)"
fi
[ $missing = 0 ] || cz_die "add what is missing and run this again"

if [ $MODE = release ]; then
    echo "==> tools/release_check.sh ${CHECK[*]:-}"
    tools/release_check.sh ${CHECK[@]+"${CHECK[@]}"}
fi
cz_container_init

# One step in the image, as the calling user. The repository is /src; in a git worktree
# the history is outside it, so the common git folder is mounted read-only at its own
# path, or `git describe` fails and the game's log names no commit.
# Under podman the container's root is the calling user, and any other uid is one of its
# subordinate ids, which cannot write to the checkout: keep-id maps the user to itself.
USERNS=()
[ "$CZ_ENGINE" != podman ] || USERNS=(--userns=keep-id)
# 12 hex digits of the SHA-256 of a host path: which checkout a build tree belongs to.
path_id() { printf '%s' "$1" | { sha256sum 2>/dev/null || shasum -a 256; } | cut -c1-12; }
RUN=("${CZ_RUN[@]}" --rm ${USERNS[@]+"${USERNS[@]}"} -u "$(id -u):$(id -g)" -e HOME=/cache/home
     -e CZ_CHECKOUT_ID="$(path_id "$ROOT")" -e CZ_XENON_ID="$(path_id "$XENON_ROOT")"
     -e CZ_WINE="${CZ_WINE:-1}" -e CZ_RUNTIME_CLEAN="${CZ_RUNTIME_CLEAN:-}"
     -e CZ_CMAKE_ARGS="${CZ_CMAKE_ARGS:-}"
     -e CCACHE_DIR=/cache/ccache -e CCACHE_MAXSIZE=20G -e CCACHE_BASEDIR=/src
     -v "$VOLUME:/cache" -v "$ROOT:/src"
     -v "$XENON_ROOT:/xenon:ro" -v "$XENOS_ROOT:/xenos:ro"
     -v "$XLIVE_ROOT:/xlive:ro" -v "$XLIVE_LAUNCHER_ROOT:/xlive_launcher:ro")
# The decode check reads the game's music. --mount, for the reason below.
[ $MODE != release ] || RUN+=(--mount "type=bind,src=$(cd "$GAME_ASSETS/game" && pwd -P),dst=/game,readonly")
GITDIR=$(cd "$(git rev-parse --git-common-dir 2>/dev/null || echo .)" && pwd)
# --mount, not -v: Docker's -v parser turned this destination, ".../.git" under a folder
# with an accented name, into ".../o" (seen 2026-12-29).
case $GITDIR/ in "$ROOT"/*) ;; *) RUN+=(--mount "type=bind,src=$GITDIR,dst=$GITDIR,readonly") ;; esac
RUN+=(-w /src "$IMAGE")
in_image() { "${RUN[@]}" bash /src/tools/release/windows-cross/steps.sh "$1"; }

step_image() {
    "${CZ_BUILD[@]}" -t "$IMAGE" --build-arg "LLVM_MAJOR=$LLVM_MAJOR" -f "$HERE/Containerfile" "$HERE"
    local arch
    arch=$("$CZ_ENGINE" image inspect --format '{{.Architecture}}' "$IMAGE")
    [ "$arch" = amd64 ] || { echo "FAIL: the image is $arch; Wine and the tools in it are x86-64" >&2; return 1; }
    # A new volume belongs to root; the steps run as the calling user.
    "$CZ_ENGINE" volume inspect "$VOLUME" >/dev/null 2>&1 || "$CZ_ENGINE" volume create "$VOLUME"
    "${CZ_RUN[@]}" --rm ${USERNS[@]+"${USERNS[@]}"} -u 0 -v "$VOLUME:/cache" "$IMAGE" \
        sh -c "mkdir -p /cache/home && chown $(id -u):$(id -g) /cache /cache/home"
    echo "image $IMAGE ($arch), cache volume $VOLUME"
}

# On the host: XenonRecomp is this machine's own build, as for the other platforms, and the
# generated C++ does not depend on the target. The gates are CLAUDE.md's: zero "jump
# outside function", zero "ERROR:". A file that came out the same keeps its old date.
step_ppc() {
    if [ ! -e "$ROOT/assets/game/default.xex" ]; then
        [ ! -e "$ROOT/assets" ] || { echo "FAIL: $ROOT/assets exists but has no game/default.xex" >&2; return 1; }
        ln -s "$GAME_ASSETS" "$ROOT/assets"
        echo "linked assets/ -> $GAME_ASSETS (a worktree's; assets/ is gitignored)"
    fi
    local old=$LOGS/ppc-previous log=$LOGS/xenonrecomp.log f same=0 total=0
    rm -rf "$old"
    [ ! -d ppc ] || mv ppc "$old"
    mkdir ppc   # XenonRecomp segfaults in fwrite without it
    (cd config && "$RECOMP" CaseZero.toml "$XENON_ROOT/XenonUtils/ppc_context.h") > "$log" 2>&1 \
        || { tail -20 "$log"; return 1; }
    if grep -E "jump outside function|ERROR:" "$log"; then
        echo "FAIL: the generated code is wrong, see the lines above ($log)" >&2; return 1
    fi
    [ -s ppc/ppc_recomp.0.cpp ] || { echo "FAIL: the recompiler wrote no code ($log)" >&2; return 1; }
    for f in ppc/*; do
        total=$((total + 1))
        if cmp -s "$f" "$old/${f#ppc/}"; then mv -f "$old/${f#ppc/}" "$f"; same=$((same + 1)); fi
    done
    rm -rf "$old"
    echo "ppc/: $total files, $same unchanged since the last run; no jump outside a function, no ERROR"
}

# The game's log names the build, and a bug report is read by it: the tag for a release,
# this commit for a trial (release_build_linux.sh makes the same check).
step_configure() {
    local out s
    out=$(in_image configure) || { echo "$out"; return 1; }
    echo "$out"
    s=$(echo "$out" | sed -n 's/.*Case Zero Recomp Forward .* (\(.*\)).*/\1/p')
    echo "the game's log will say: $s"
    if [ ${#CHECK[@]} = 0 ]; then
        [ "$s" = "v$(cat VERSION)" ] || { echo "FAIL: the build calls itself '$s', not v$(cat VERSION)" >&2; return 1; }
    else
        # v1.2.3-4-gabcdef0: the hash is what follows the last "g".
        case $(git rev-parse HEAD) in
            "${s##*-g}"*) [ -n "$s" ] || { echo "FAIL: no build string" >&2; return 1; } ;;
            *) echo "FAIL: the build calls itself '$s', which is not this commit" >&2; return 1 ;;
        esac
    fi
}

step_list() {
    local zip=dist-wincross/CaseZeroRecompForward-windows-x86_64.zip
    [ -f "$zip" ] && [ -f "$zip.sha256" ] || { echo "FAIL: no $zip and its .sha256" >&2; return 1; }
    [ "$(cut -d' ' -f1 "$zip.sha256")" = "$(cz_sha256 "$zip")" ] || { echo "FAIL: $zip does not match its .sha256" >&2; return 1; }
    echo "$(unzip -Z1 "$zip" | wc -l | tr -d ' ') files, $(($(wc -c < "$zip") / 1048576)) MB"
    cat "$zip.sha256"
}

if [ $MODE = probe ]; then
    cz_progress_init "$LOGS/progress.html" "Windows cross build: the probes" \
        "Image and cache volume" "Microsoft CRT and Windows SDK (xwin)" "compiler-rt for Windows" \
        "MSVC runtime DLLs" "SDL2, libcurl, Vulkan, DXC" "Toolchain probe" "Dependency probe"
    trap cz_progress_done EXIT
    cz_step "Image and cache volume" step_image
    cz_step "Microsoft CRT and Windows SDK (xwin)" in_image xwin
    cz_step "compiler-rt for Windows" in_image compiler_rt
    cz_step "MSVC runtime DLLs" in_image redist
    cz_step "SDL2, libcurl, Vulkan, DXC" in_image deps
    cz_step "Toolchain probe" in_image probe
    cz_step "Dependency probe" in_image deps_probe
    echo "==> Next: run dist-wincross/cz_cross_probe.exe and dist-wincross/deps/cz_cross_deps_probe.exe on a Windows PC."
    exit 0
fi

cz_progress_init "$LOGS/progress.html" "Windows cross build: CaseZeroRecompForward-windows-x86_64.zip" \
    "Image and cache volume" "Microsoft CRT and Windows SDK (xwin)" "compiler-rt for Windows" \
    "MSVC runtime DLLs" "SDL2, libcurl, Vulkan, DXC" "XenonUtils, fmt, xxhash" "ffmpeg (XMA only, LGPL)" \
    "ffmpeg decodes the game's music" "Regenerate ppc/ (XenonRecomp)" "Configure the runtime" "Build cz_runtime.exe" \
    "Check the exe's version" "Stage, check and zip" "The zip"
trap cz_progress_done EXIT
cz_step "Image and cache volume" step_image
cz_step "Microsoft CRT and Windows SDK (xwin)" in_image xwin
cz_step "compiler-rt for Windows" in_image compiler_rt
cz_step "MSVC runtime DLLs" in_image redist
cz_step "SDL2, libcurl, Vulkan, DXC" in_image deps
cz_step "XenonUtils, fmt, xxhash" in_image xenon
cz_step "ffmpeg (XMA only, LGPL)" in_image ffmpeg
cz_step "ffmpeg decodes the game's music" in_image ffmpeg_decode
cz_step "Regenerate ppc/ (XenonRecomp)" step_ppc
cz_step "Configure the runtime" step_configure
cz_step "Build cz_runtime.exe" in_image build
cz_step "Check the exe's version" in_image check
cz_step "Stage, check and zip" in_image package
cz_step "The zip" step_list
[ "${CZ_WINE:-1}" != 0 ] || echo "==> CZ_WINE=0: nothing built here has run. The Windows PC run decides."
echo "==> Next: unzip it on a Windows PC without the dev tree and play through the first run."
