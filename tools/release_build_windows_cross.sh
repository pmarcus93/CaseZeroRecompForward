#!/usr/bin/env bash
# Build the Windows release on Linux (docs/windows-cross-build-plan.md), inside a container.
#
# WHY IT EXISTS. The Windows build already uses clang-cl and lld-link, which are cross
# compilers. What only a Windows PC had were Microsoft's C++ runtime and the Windows SDK;
# xwin downloads both from Microsoft's own package manifest. Running xwin is accepting
# Microsoft's licence for them, so this script asks for that explicitly
# (CZ_ACCEPT_MS_LICENSE=1) instead of passing --accept-license on its own. The files stay
# in thirdparty/wincross/ (gitignored) and in no image.
#
# The plan is executed in phases; each phase is a subcommand, so a phase can be rerun on
# its own. So far:
#
#   probe    phase 0: the image, the CRT and SDK, compiler-rt, and a small program that
#            uses what cz_runtime.exe uses (tools/release/windows-cross/probe), built,
#            inspected and run under Wine
#
# Every run writes a progress page, thirdparty/wincross/progress.html, that a browser
# reloads by itself (tools/release/windows-cross/progress.sh); CZ_OPEN_PROGRESS=1 opens it.
#
#   CZ_ACCEPT_MS_LICENSE=1 tools/release_build_windows_cross.sh probe
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
HERE=$ROOT/tools/release/windows-cross
CACHE=$ROOT/thirdparty/wincross
IMAGE=${CZ_WINCROSS_IMAGE:-cz-wincross:1}

# Pins. The CRT and SDK match the Windows build laptop (windows-build-setup.md §3: VC143,
# SDK 22621). compiler-rt comes from LLVM's own Windows release of the container's major;
# apt.llvm.org may be a point release ahead, and the builtins' ABI is stable across those.
LLVM_MAJOR=23
LLVM_WIN_VERSION=23.1.7
LLVM_WIN_ARCHIVE=clang+llvm-$LLVM_WIN_VERSION-x86_64-pc-windows-msvc.tar.zst
# The hash was recorded from the first download (2026-12-29); LLVM publishes signatures,
# not plain checksums, for this archive.
LLVM_WIN_SHA256=${CZ_LLVM_WIN_SHA256:-525654af41500b4ead89a02f1657d23fc1351ffb3950a936155fd19bf77c5322}
SDK_VERSION=${CZ_WIN_SDK_VERSION:-10.0.22621}
# The cache folder of the layout. A change to the splat options gets a new name rather than
# a removal of the old one.
SYSROOT_DIR=winsysroot-msarch

# shellcheck source=tools/release/container.sh
. "$ROOT/tools/release/container.sh"
# shellcheck source=tools/release/windows-cross/progress.sh
. "$HERE/progress.sh"

# One command in the image, as the calling user, with the repository at /src and the
# cache at /cache. The xwin layout and compiler-rt are mounted read-only where the
# toolchain file and the runtime's compiler-rt glob expect them.
in_image() {
    mkdir -p "$CACHE/home" "$CACHE/$SYSROOT_DIR" "$CACHE/compiler-rt"
    "${CZ_RUN[@]}" --rm -u "$(id -u):$(id -g)" \
        -e HOME=/cache/home -e CZ_WINSYSROOT=/winsysroot \
        -v "$ROOT:/src" -v "$CACHE:/cache" \
        -v "$CACHE/$SYSROOT_DIR:/winsysroot:ro" \
        -v "$CACHE/compiler-rt:/usr/lib/llvm-$LLVM_MAJOR/lib/clang/$LLVM_MAJOR/lib/windows:ro" \
        -w /src "$IMAGE" "$@"
}

step_image() {
    "${CZ_BUILD[@]}" -t "$IMAGE" --build-arg "LLVM_MAJOR=$LLVM_MAJOR" -f "$HERE/Containerfile" "$HERE"
    in_image clang-cl --version
    in_image xwin --version
}

step_xwin() {
    if [ -f "$CACHE/$SYSROOT_DIR/.cz-done" ]; then
        echo "already laid out: $(cat "$CACHE/$SYSROOT_DIR/.cz-done")"
        return 0
    fi
    # The splat writes into the read-write cache mount, not the read-only /winsysroot one.
    # --preserve-ms-arch-notation keeps Microsoft's `x64` folder names, which is where
    # /winsysroot looks; xwin's default `x86_64` leaves lld-link with no kernel32.lib. The
    # case symlinks stay on: the runtime includes both <windows.h> and <Windows.h>.
    in_image xwin --accept-license --cache-dir /cache/xwin-cache --sdk-version "$SDK_VERSION" \
        splat --use-winsysroot-style --preserve-ms-arch-notation --output "/cache/$SYSROOT_DIR"
    echo "sdk $SDK_VERSION, xwin $(in_image xwin --version), $(date -u +%FT%TZ)" > "$CACHE/$SYSROOT_DIR/.cz-done"
    find "$CACHE/$SYSROOT_DIR" -maxdepth 4 -type d | sed "s|$CACHE/||" | sort
}

step_compiler_rt() {
    if [ -f "$CACHE/compiler-rt/clang_rt.builtins-x86_64.lib" ]; then
        ls -l "$CACHE/compiler-rt"
        return 0
    fi
    local dl=$CACHE/downloads
    mkdir -p "$dl"
    if [ ! -f "$dl/$LLVM_WIN_ARCHIVE" ]; then
        curl -fL --retry 3 -o "$dl/$LLVM_WIN_ARCHIVE.part" \
            "https://github.com/llvm/llvm-project/releases/download/llvmorg-$LLVM_WIN_VERSION/$LLVM_WIN_ARCHIVE"
        mv "$dl/$LLVM_WIN_ARCHIVE.part" "$dl/$LLVM_WIN_ARCHIVE"
    fi
    local got
    got=$(cz_sha256 "$dl/$LLVM_WIN_ARCHIVE")
    echo "sha256 $got  $LLVM_WIN_ARCHIVE"
    if [ -n "$LLVM_WIN_SHA256" ] && [ "$got" != "$LLVM_WIN_SHA256" ]; then
        echo "FAIL: expected $LLVM_WIN_SHA256" >&2
        return 1
    fi
    # Only the resource directory's Windows libraries: the builtins, and the profile
    # runtime a PGO build links (runtime/CMakeLists.txt, CZ_PPC_PGO).
    local tmp=$CACHE/compiler-rt.tmp
    rm -rf "$tmp" && mkdir -p "$tmp"
    # LLVM compresses with a 1 GiB window, past zstd's default limit, hence --long=31.
    zstd -dc --long=31 "$dl/$LLVM_WIN_ARCHIVE" |
        tar -x -C "$tmp" --wildcards "*/lib/clang/$LLVM_MAJOR/lib/windows/*"
    find "$tmp" -path "*/lib/windows/*.lib" -exec cp {} "$CACHE/compiler-rt/" \;
    rm -rf "$tmp"
    [ -f "$CACHE/compiler-rt/clang_rt.builtins-x86_64.lib" ] || { echo "FAIL: no builtins in the archive" >&2; return 1; }
    ls -l "$CACHE/compiler-rt"
}

# The five MSVC runtime DLLs the zip ships (release_package_windows.ps1). xwin does not lay
# out the redistributable, but the Visual Studio manifest it downloaded lists it: the
# CRT.Redist.X64.base package of the same version as the CRT we link, with its SHA-256.
REDIST_DLLS="vcruntime140.dll vcruntime140_1.dll msvcp140.dll msvcp140_2.dll msvcp140_atomic_wait.dll"
step_redist() {
    local out=$CACHE/redist f
    if [ -f "$out/.cz-done" ]; then cat "$out/.cz-done"; ls -l "$out"; return 0; fi
    local crt
    crt=$(ls "$CACHE/$SYSROOT_DIR/VC/Tools/MSVC")
    [ "$(echo "$crt" | wc -l)" = 1 ] || { echo "FAIL: expected one CRT version, found: $crt" >&2; return 1; }
    local vsman
    vsman=$(ls "$CACHE"/xwin-cache/dl/*.vsman | head -1)
    # name|url|sha256 of the package's one payload, from the manifest.
    local entry
    entry=$(python3 -I - "$vsman" "Microsoft.VC.$crt.CRT.Redist.X64.base" <<'PY'
import json, sys
m = json.load(open(sys.argv[1]))
hits = [p for p in m["packages"] if p["id"] == sys.argv[2]]
if len(hits) != 1 or len(hits[0].get("payloads", [])) != 1:
    sys.exit(f"{sys.argv[2]}: {len(hits)} packages in the manifest, expected one with one payload")
pl = hits[0]["payloads"][0]
print(f'{pl["fileName"]}|{pl["url"]}|{pl["sha256"].lower()}')
PY
    ) || return 1
    local name=${entry%%|*} rest=${entry#*|}
    local url=${rest%%|*} sha=${rest##*|}
    local dl=$CACHE/downloads
    mkdir -p "$dl" "$out"
    [ -f "$dl/$name" ] || { curl -fL --retry 3 -o "$dl/$name.part" "$url" && mv "$dl/$name.part" "$dl/$name"; }
    [ "$(cz_sha256 "$dl/$name")" = "$sha" ] || { echo "FAIL: $name does not match the manifest's SHA-256 $sha" >&2; return 1; }
    echo "sha256 $sha  $name (matches the manifest)"
    # A .vsix is a zip; the DLLs sit under Contents/VC/Redist/MSVC/<ver>/x64/Microsoft.VC143.CRT/.
    for f in $REDIST_DLLS; do
        unzip -j -o "$dl/$name" "Contents/VC/Redist/MSVC/*/x64/Microsoft.VC143.CRT/$f" -d "$out" >/dev/null \
            || { echo "FAIL: $f is not in $name" >&2; return 1; }
    done
    echo "$name, CRT $crt" > "$out/.cz-done"
    ls -l "$out"
}

step_probe_build() {
    in_image bash -c '
        set -e
        rm -rf /cache/probe-build
        cmake -S tools/release/windows-cross/probe -B /cache/probe-build -G Ninja \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_TOOLCHAIN_FILE=/src/tools/release/windows-cross/clang-cl.cmake
        cmake --build /cache/probe-build -v
        file /cache/probe-build/cz_cross_probe.exe'
}

# What the packager will check on cz_runtime.exe, asked of the probe: its imports (which
# must include the two separate MSVC runtime files) and its version block.
step_probe_inspect() {
    in_image bash -c '
        set -e
        exe=/cache/probe-build/cz_cross_probe.exe
        imports=$(llvm-readobj --coff-imports "$exe" | sed -n "s/^ *Name: \(.*\.dll\)$/\1/Ip" | sort -u)
        echo "imports:"; echo "$imports" | sed "s/^/    /"
        for need in onecore msvcp140_atomic_wait.dll msvcp140_2.dll vcruntime140.dll; do
            case $need in
                onecore) echo "$imports" | grep -qi "^api-ms-win-core-memory" \
                            || { echo "FAIL: no api-ms-win-core-memory import (onecore.lib)"; exit 1; } ;;
                *) echo "$imports" | grep -qix "$need" || { echo "FAIL: $need is not imported"; exit 1; } ;;
            esac
        done
        llvm-readobj --coff-resources "$exe" | grep -E "Type:|Name:" | sed "s/^/    /"
        strings -el "$exe" | grep -A1 -x ProductVersion | tail -1 | grep -x "0.0.1" \
            || { echo "FAIL: no ProductVersion 0.0.1 in the version block"; exit 1; }
        echo "OK: imports and version block as expected"'
    mkdir -p "$ROOT/dist-wincross"
    cp "$CACHE/probe-build/cz_cross_probe.exe" "$ROOT/dist-wincross/"
    for f in $REDIST_DLLS; do cp "$CACHE/redist/$f" "$ROOT/dist-wincross/"; done
    echo "copied to dist-wincross/ with the MSVC runtime DLLs, for the run on a Windows PC"
}

# The exe runs beside Microsoft's own runtime DLLs, as in the zip. Wine has builtin copies
# of them, and its 9.0 msvcp140_2 lacks __std_smf_hypot3 (seen 2026-12-29), so the
# override tells Wine to load the files beside the exe first. That also makes this run
# a check of the DLLs the zip will carry, not of Wine's.
step_probe_wine() {
    local run=$CACHE/probe-run
    mkdir -p "$run"
    cp "$CACHE/probe-build/cz_cross_probe.exe" "$run/"
    for f in $REDIST_DLLS; do cp "$CACHE/redist/$f" "$run/"; done
    in_image bash -c '
        export WINEDEBUG=-all WINEPREFIX=/cache/home/wine
        export WINEDLLOVERRIDES="vcruntime140,vcruntime140_1,msvcp140,msvcp140_2,msvcp140_atomic_wait=n"
        [ -d "$WINEPREFIX" ] || wineboot --init 2>/dev/null
        wine /cache/probe-run/cz_cross_probe.exe'
}

phase_probe() {
    [ "${CZ_ACCEPT_MS_LICENSE:-}" = 1 ] || cz_die "xwin downloads Microsoft's CRT and Windows SDK, under Microsoft's licence.
  Set CZ_ACCEPT_MS_LICENSE=1 to accept it and run this again."
    cz_container_init
    cz_progress_init "$CACHE/progress.html" "Windows cross build, phase 0: the toolchain probe" \
        "Build the container image" \
        "Lay out the MSVC CRT and Windows SDK (xwin)" \
        "Fetch clang's Windows compiler-rt" \
        "Fetch the MSVC runtime DLLs (redist)" \
        "Build the probe" \
        "Check the probe's imports and version block" \
        "Run the probe under Wine"
    [ "${CZ_OPEN_PROGRESS:-}" = 1 ] && command -v xdg-open >/dev/null && xdg-open "$CACHE/progress.html" >/dev/null 2>&1 &
    trap cz_progress_done EXIT
    cz_step "Build the container image" step_image
    cz_step "Lay out the MSVC CRT and Windows SDK (xwin)" step_xwin
    cz_step "Fetch clang's Windows compiler-rt" step_compiler_rt
    cz_step "Fetch the MSVC runtime DLLs (redist)" step_redist
    cz_step "Build the probe" step_probe_build
    cz_step "Check the probe's imports and version block" step_probe_inspect
    cz_step "Run the probe under Wine" step_probe_wine
    echo "==> phase 0 done. Next: run dist-wincross/cz_cross_probe.exe on a Windows PC; it must end with 'OK: 0 failure(s)'."
}

case ${1:-} in
    probe) phase_probe ;;
    *) echo "usage: $0 probe" >&2; exit 2 ;;
esac
