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
#   deps     phase 1: SDL2, libcurl, the Vulkan headers and import library, and DXC, each
#            pinned by SHA-256, then a program that links and loads all four the way the
#            runtime does (tools/release/windows-cross/deps_probe), run under Wine.
#            Needs phase 0's cache.
#   xenon    phase 2: XenonUtils, fmt and xxhash from the patched XenonRecomp checkout
#            (CZ_XENON_ROOT), as Windows .lib files in thirdparty/wincross/xenon-build
#   ffmpeg   phase 3: the XMA-only LGPL ffmpeg (tools/build_ffmpeg_lgpl.sh, its cross
#            mode) into thirdparty/wincross/deps/ffmpeg-lgpl
#   runtime  phase 4: ppc/ regenerated from config/ (XenonRecomp's Linux build, the game
#            image from CZ_GAME_ASSETS), then cz_runtime.exe configured and built with
#            the release flags of releasing.md, its imports and version checked, and
#            --smoke run under Wine. ccache keeps a rebuild cheap (thirdparty/wincross/ccache).
#   package  phase 5: tools/release_package_windows_cross.sh, the twin of the PowerShell
#            packager, writes dist-wincross/CaseZeroRecompForward-windows-x86_64.zip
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

# Phase 1's downloads, the versions the Windows build laptop uses (windows-build-setup.md,
# releasing.md). The hashes were recorded from the first download (2026-12-29).
SDL2_VERSION=2.32.10
SDL2_ZIP=SDL2-devel-$SDL2_VERSION-VC.zip
SDL2_URL=https://github.com/libsdl-org/SDL/releases/download/release-$SDL2_VERSION/$SDL2_ZIP
SDL2_SHA256=af347939395a58b365846aaea27391e69f9ec9d4dd650d6ac40802159b418a6e
CURL_BUILD=8.24.0_4
CURL_ZIP=curl-$CURL_BUILD-win64-mingw.zip
CURL_URL=https://curl.se/windows/dl-$CURL_BUILD/$CURL_ZIP
CURL_SHA256=0dde57adcdb805c3eb0a1200d944527c19c16bddc84c5465ce3efdad7b4e4064
VULKAN_VERSION=1.4.350
VULKAN_HEADERS_TGZ=Vulkan-Headers-$VULKAN_VERSION.tar.gz
VULKAN_HEADERS_URL=https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/v$VULKAN_VERSION.tar.gz
VULKAN_HEADERS_SHA256=6dd105e5cc7ddab6e7b611ae2c1872740d1727557cc8bf9daf13d6de1e4b3999
VULKAN_DEF=vulkan-1-$VULKAN_VERSION.def
VULKAN_DEF_URL=https://raw.githubusercontent.com/KhronosGroup/Vulkan-Loader/v$VULKAN_VERSION/loader/vulkan-1.def
VULKAN_DEF_SHA256=9ba339b7f5ee2df28487698a6840ecf095fac58b415c2c89ad9f161e9d316378
# DXC is not downloaded: it is the copy in the patched XenosRecomp checkout, the same file
# the Windows build ships (windows-build-setup.md §5).
XENOS_ROOT=${CZ_XENOS_ROOT:-$HOME/GithubRepo/XenosRecomp}
# Phase 2: the patched XenonRecomp. Its Linux build/ keeps producing ppc/; the Windows
# libraries go to a build tree of their own in the cache.
XENON_ROOT=${CZ_XENON_ROOT:-$HOME/GithubRepo/XenonRecomp}
# Phase 3: ffmpeg's source, pinned. The hash was recorded from the first download
# (2026-12-29); tools/build_ffmpeg_lgpl.sh prints the same line on every platform.
FFMPEG_VERSION=8.1.2
FFMPEG_SHA256=464beb5e7bf0c311e68b45ae2f04e9cc2af88851abb4082231742a74d97b524c
# Phase 4: the sibling checkouts the runtime compiles from (windows-build-setup.md §5), and
# the unpacked game a worktree does not have. assets/ is gitignored, so a worktree gets a
# link to another checkout's.
XLIVE_ROOT=${CZ_XLIVE_ROOT:-$HOME/GithubRepo/XenonLive}
XLIVE_LAUNCHER_ROOT=${CZ_XLIVE_LAUNCHER_ROOT:-$HOME/GithubRepo/XenonLive_Launcher}
GAME_ASSETS=${CZ_GAME_ASSETS:-$ROOT/assets}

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

# Download $1 to downloads/$2 once and check it against $3.
fetch_pinned() {
    local f=$CACHE/downloads/$2
    mkdir -p "$CACHE/downloads"
    [ -f "$f" ] || { curl -fL --retry 3 -o "$f.part" "$1" && mv "$f.part" "$f"; }
    local got
    got=$(cz_sha256 "$f")
    if [ "$got" != "$3" ]; then echo "FAIL: $2 is $got, expected $3" >&2; return 1; fi
    echo "sha256 $got  $2 (pinned)"
}

DEPS=$CACHE/deps

step_sdl2() {
    fetch_pinned "$SDL2_URL" "$SDL2_ZIP" "$SDL2_SHA256"
    mkdir -p "$DEPS"
    unzip -q -o "$CACHE/downloads/$SDL2_ZIP" -d "$DEPS"
    local d=$DEPS/SDL2-$SDL2_VERSION
    # The runtime finds SDL2 through sdl2-config.cmake; the packager looks in lib\x64.
    for f in cmake/sdl2-config.cmake include/SDL.h lib/x64/SDL2.lib lib/x64/SDL2.dll; do
        [ -f "$d/$f" ] || { echo "FAIL: no $f in $SDL2_ZIP" >&2; return 1; }
    done
    file "$d/lib/x64/SDL2.dll" | grep -q "PE32+.*x86-64" || { echo "FAIL: SDL2.dll is not x86-64" >&2; return 1; }
    file "$d/lib/x64/SDL2.dll"
}

step_curl() {
    fetch_pinned "$CURL_URL" "$CURL_ZIP" "$CURL_SHA256"
    mkdir -p "$DEPS"
    unzip -q -o "$CACHE/downloads/$CURL_ZIP" -d "$DEPS"
    local d=$DEPS/curl-$CURL_BUILD-win64-mingw
    for f in include/curl/curl.h lib/libcurl.dll.a bin/libcurl-x64.dll COPYING.txt; do
        [ -f "$d/$f" ] || { echo "FAIL: no $f in $CURL_ZIP" >&2; return 1; }
    done
    # The packager ships one licence per library linked into the DLL (dep/*, less trurl).
    local dir n=0
    for dir in "$d"/dep/*/; do
        [ "$(basename "$dir")" = trurl ] && continue
        # find, not ls | grep -q: under pipefail that fails when grep stops early.
        [ -n "$(find "$dir" -maxdepth 1 -type f \( -name 'COPYING*' -o -name 'LICENSE*' \))" ] ||
            { echo "FAIL: no licence in $dir" >&2; return 1; }
        n=$((n + 1))
    done
    echo "$n libraries in dep/, each with its licence"
    file "$d/bin/libcurl-x64.dll"
}

# Vulkan-Headers for the headers; the import library comes from the loader's own export
# list, so no Vulkan SDK installer is needed. vulkan-1.dll itself is the GPU driver's.
step_vulkan() {
    fetch_pinned "$VULKAN_HEADERS_URL" "$VULKAN_HEADERS_TGZ" "$VULKAN_HEADERS_SHA256"
    fetch_pinned "$VULKAN_DEF_URL" "$VULKAN_DEF" "$VULKAN_DEF_SHA256"
    local d=$DEPS/vulkan
    mkdir -p "$d/lib"
    tar -xzf "$CACHE/downloads/$VULKAN_HEADERS_TGZ" -C "$d"
    rm -rf "$d/include" && mv "$d/Vulkan-Headers-$VULKAN_VERSION/include" "$d/include"
    rm -rf "$d/Vulkan-Headers-$VULKAN_VERSION"
    in_image llvm-dlltool -m i386:x86-64 -d "/cache/downloads/$VULKAN_DEF" -l /cache/deps/vulkan/lib/vulkan-1.lib
    local n
    n=$(in_image llvm-nm /cache/deps/vulkan/lib/vulkan-1.lib | grep -c " T vk") || true
    echo "vulkan-1.lib: $n vk entry points"
    [ "$n" -ge 200 ] || { echo "FAIL: expected the loader's 265 exports, found $n" >&2; return 1; }
}

step_dxc() {
    local src=$XENOS_ROOT/thirdparty/dxc-bin
    [ -f "$src/bin/x64/dxcompiler.dll" ] || { echo "FAIL: no $src/bin/x64/dxcompiler.dll (set CZ_XENOS_ROOT)" >&2; return 1; }
    mkdir -p "$DEPS/dxc"
    cp "$src/bin/x64/dxcompiler.dll" "$DEPS/dxc/"
    file "$DEPS/dxc/dxcompiler.dll" | grep -q "PE32+.*x86-64" || { echo "FAIL: dxcompiler.dll is not x86-64" >&2; return 1; }
    echo "sha256 $(cz_sha256 "$DEPS/dxc/dxcompiler.dll")  dxcompiler.dll (from $src)"
}

step_deps_probe_build() {
    in_image bash -c '
        set -e
        rm -rf /cache/deps-probe-build
        cmake -S tools/release/windows-cross/deps_probe -B /cache/deps-probe-build -G Ninja \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_TOOLCHAIN_FILE=/src/tools/release/windows-cross/clang-cl.cmake \
            -DCZ_SDL2_PREFIX=/cache/deps/SDL2-'"$SDL2_VERSION"' \
            -DVulkan_INCLUDE_DIR=/cache/deps/vulkan/include \
            -DVulkan_LIBRARY=/cache/deps/vulkan/lib/vulkan-1.lib \
            -DCURL_INCLUDE_DIR=/cache/deps/curl-'"$CURL_BUILD"'-win64-mingw/include \
            -DCURL_LIBRARY=/cache/deps/curl-'"$CURL_BUILD"'-win64-mingw/lib/libcurl.dll.a
        cmake --build /cache/deps-probe-build
        llvm-readobj --coff-imports /cache/deps-probe-build/cz_cross_deps_probe.exe |
            sed -n "s/^ *Name: \(.*\.dll\)$/    \1/Ip" | sort -u'
}

# The DLLs beside the exe as in the zip: SDL2, libcurl, DXC and the MSVC runtime.
# vulkan-1.dll is Wine's, as on Windows it is the driver's.
step_deps_probe_wine() {
    local run=$CACHE/deps-probe-run f
    mkdir -p "$run"
    cp "$CACHE/deps-probe-build/cz_cross_deps_probe.exe" "$DEPS/SDL2-$SDL2_VERSION/lib/x64/SDL2.dll" \
        "$DEPS/curl-$CURL_BUILD-win64-mingw/bin/libcurl-x64.dll" "$DEPS/dxc/dxcompiler.dll" "$run/"
    for f in $REDIST_DLLS; do cp "$CACHE/redist/$f" "$run/"; done
    in_image bash -c '
        export WINEDEBUG=-all WINEPREFIX=/cache/home/wine
        export WINEDLLOVERRIDES="vcruntime140,vcruntime140_1,msvcp140,msvcp140_2,msvcp140_atomic_wait=n"
        [ -d "$WINEPREFIX" ] || wineboot --init 2>/dev/null
        # Under Xvfb: Wine loads Vulkan through its X11 driver, which needs a display.
        # Xvfb is started by hand, not through xvfb-run: as the container'"'"'s first process
        # xvfb-run never sees Xvfb'"'"'s ready signal and waits forever (seen 2026-12-29).
        Xvfb :99 -screen 0 1280x720x24 -nolisten tcp >/dev/null 2>&1 &
        for i in $(seq 50); do [ -e /tmp/.X11-unix/X99 ] && break; sleep 0.1; done
        [ -e /tmp/.X11-unix/X99 ] || { echo "FAIL: Xvfb did not start"; exit 1; }
        DISPLAY=:99 wine /cache/deps-probe-run/cz_cross_deps_probe.exe'
    mkdir -p "$ROOT/dist-wincross/deps"
    cp "$run"/* "$ROOT/dist-wincross/deps/"
    echo "copied to dist-wincross/deps/, for the run on a Windows PC"
}

phase_deps() {
    need_phase0
    cz_container_init
    cz_progress_init "$CACHE/progress.html" "Windows cross build, phase 1: the dependencies" \
        "Build the container image" \
        "Fetch SDL2 (libsdl.org Windows build)" \
        "Fetch libcurl (curl-for-win)" \
        "Make the Vulkan headers and import library" \
        "Take DXC from XenosRecomp" \
        "Build the dependency probe" \
        "Run the dependency probe under Wine"
    trap cz_progress_done EXIT
    cz_step "Build the container image" step_image
    cz_step "Fetch SDL2 (libsdl.org Windows build)" step_sdl2
    cz_step "Fetch libcurl (curl-for-win)" step_curl
    cz_step "Make the Vulkan headers and import library" step_vulkan
    cz_step "Take DXC from XenosRecomp" step_dxc
    cz_step "Build the dependency probe" step_deps_probe_build
    cz_step "Run the dependency probe under Wine" step_deps_probe_wine
    echo "==> phase 1 done. Next: run dist-wincross/deps/cz_cross_deps_probe.exe on a Windows PC."
}

# Phases 1 to 3 build against phase 0's layout.
need_phase0() {
    [ "${CZ_ACCEPT_MS_LICENSE:-}" = 1 ] || cz_die "this builds against Microsoft's CRT and Windows SDK (phase 0).
  Set CZ_ACCEPT_MS_LICENSE=1 to accept Microsoft's licence and run this again."
    local f
    for f in "$CACHE/$SYSROOT_DIR/.cz-done" "$CACHE/redist/.cz-done" "$CACHE/compiler-rt/clang_rt.builtins-x86_64.lib"; do
        [ -f "$f" ] || cz_die "no $f: run phase 0 first ($0 probe)"
    done
}

# ---- phase 2: XenonUtils -------------------------------------------------------------

# The checkout is mounted read-only: the Windows build must not touch the tree the Linux
# XenonRecomp is built from. CMAKE_MSVC_RUNTIME_LIBRARY comes from the toolchain file
# (MultiThreadedDLL), which XenonRecomp's CMakeLists respects when it is set (patch 0013).
step_xenon_build() {
    [ -f "$XENON_ROOT/XenonUtils/CMakeLists.txt" ] || { echo "FAIL: no XenonRecomp at $XENON_ROOT (set CZ_XENON_ROOT)" >&2; return 1; }
    echo "XenonRecomp: $XENON_ROOT at $(git -C "$XENON_ROOT" log --oneline -1)"
    "${CZ_RUN[@]}" --rm -u "$(id -u):$(id -g)" \
        -e HOME=/cache/home -e CZ_WINSYSROOT=/winsysroot \
        -v "$ROOT:/src:ro" -v "$CACHE:/cache" -v "$XENON_ROOT:/xenon:ro" \
        -v "$CACHE/$SYSROOT_DIR:/winsysroot:ro" \
        -v "$CACHE/compiler-rt:/usr/lib/llvm-$LLVM_MAJOR/lib/clang/$LLVM_MAJOR/lib/windows:ro" \
        -w /cache "$IMAGE" bash -c '
        set -e
        rm -rf /cache/xenon-build
        cmake -S /xenon -B /cache/xenon-build -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_TOOLCHAIN_FILE=/src/tools/release/windows-cross/clang-cl.cmake
        cmake --build /cache/xenon-build --target XenonUtils fmt xxhash'
}

# The three files runtime/CMakeLists.txt links on Windows, where it looks for them, each a
# COFF archive. The C++ two must carry the /MD mark lld-link compares across the link
# (/failifmismatch RuntimeLibrary), or the runtime's final link fails.
step_xenon_check() {
    in_image bash -c '
        set -e
        b=/cache/xenon-build
        for lib in XenonUtils/XenonUtils.lib thirdparty/fmt/fmt.lib thirdparty/xxHash/cmake_unofficial/xxhash.lib; do
            [ -f "$b/$lib" ] || { echo "FAIL: no $lib"; exit 1; }
            n=$(llvm-ar t "$b/$lib" | wc -l)
            machine=$(llvm-readobj --file-headers "$b/$lib" | sed -n "s/^ *Machine: //p" | sort -u | tr "
" " ")
            printf "    %-48s %3d objects  %s
" "$lib" "$n" "$machine"
            echo "$machine" | grep -q "IMAGE_FILE_MACHINE_AMD64" || { echo "FAIL: $lib is not x64"; exit 1; }
        done
        for lib in XenonUtils/XenonUtils.lib thirdparty/fmt/fmt.lib; do
            strings "$b/$lib" | grep -q "RuntimeLibrary=MD_DynamicRelease" ||
                { echo "FAIL: $lib is not built for the DLL runtime (/MD)"; exit 1; }
        done
        echo "OK: all three are x64, and the C++ two are /MD"'
}

phase_xenon() {
    need_phase0
    cz_container_init
    cz_progress_init "$CACHE/progress.html" "Windows cross build, phase 2: XenonUtils" \
        "Build the container image" \
        "Build XenonUtils, fmt and xxhash" \
        "Check the three libraries"
    trap cz_progress_done EXIT
    cz_step "Build the container image" step_image
    cz_step "Build XenonUtils, fmt and xxhash" step_xenon_build
    cz_step "Check the three libraries" step_xenon_check
}

# ---- phase 3: ffmpeg -----------------------------------------------------------------

step_ffmpeg_source() {
    mkdir -p "$CACHE/ffmpeg-work"
    local t=$CACHE/ffmpeg-work/ffmpeg-$FFMPEG_VERSION.tar.xz
    [ -f "$t" ] || { curl -fL --retry 3 -o "$t.part" "https://ffmpeg.org/releases/ffmpeg-$FFMPEG_VERSION.tar.xz" && mv "$t.part" "$t"; }
    [ "$(cz_sha256 "$t")" = "$FFMPEG_SHA256" ] || { echo "FAIL: $t does not match $FFMPEG_SHA256" >&2; return 1; }
    echo "sha256 $FFMPEG_SHA256  ffmpeg-$FFMPEG_VERSION.tar.xz (pinned)"
}

# The script itself makes the licence check (config.h), the size of each DLL and the
# import check; it prints configure's and make's logs' tails when either fails.
step_ffmpeg_build() {
    in_image env CZ_FFMPEG_CROSS=win64 CZ_FFMPEG_WORK=/cache/ffmpeg-work \
        bash tools/build_ffmpeg_lgpl.sh /cache/deps/ffmpeg-lgpl
}

# What the packager checks on the DLL (release_package_windows.ps1), and what the
# runtime's CMake looks for: the configure line embedded in avcodec, no GPL or non-free
# part, the two import libraries, and the fourteen functions the runtime calls.
step_ffmpeg_check() {
    in_image bash -c '
        set -e
        p=/cache/deps/ffmpeg-lgpl
        # The import libraries sit in bin/ beside the DLLs, where ffmpeg installs them for
        # MSVC-style builds; runtime/CMakeLists.txt searches lib/ and bin/.
        for f in bin/avcodec-62.dll bin/avutil-60.dll bin/avcodec.lib bin/avutil.lib include/libavcodec/avcodec.h; do
            [ -f "$p/$f" ] || { echo "FAIL: no $f"; ls -R "$p" | head -40; exit 1; }
        done
        strings "$p/bin/avcodec-62.dll" | grep -q -- "--disable-everything" || { echo "FAIL: no --disable-everything in avcodec-62.dll"; exit 1; }
        if strings "$p/bin/avcodec-62.dll" | grep -qE -- "--enable-(gpl|nonfree)"; then echo "FAIL: GPL or non-free"; exit 1; fi
        echo "configure line embedded in avcodec-62.dll: XMA only, LGPL"
        exports=$(llvm-readobj --coff-exports "$p/bin/avcodec-62.dll" "$p/bin/avutil-60.dll" | sed -n "s/^ *Name: //p")
        missing=0
        for fn in avcodec_alloc_context3 avcodec_find_decoder avcodec_free_context avcodec_open2                   avcodec_send_packet avcodec_receive_frame av_frame_alloc av_frame_free                   av_packet_alloc av_packet_free av_mallocz av_channel_layout_default                   av_get_sample_fmt_name av_sample_fmt_is_planar; do
            echo "$exports" | grep -qx "$fn" || { echo "FAIL: $fn is not exported"; missing=1; }
        done
        [ $missing = 0 ] && echo "OK: the 14 functions the runtime calls are exported"
        exit $missing'
}

phase_ffmpeg() {
    need_phase0
    cz_container_init
    cz_progress_init "$CACHE/progress.html" "Windows cross build, phase 3: ffmpeg (XMA only, LGPL)" \
        "Build the container image" \
        "Fetch ffmpeg's source" \
        "Build ffmpeg with clang-cl" \
        "Check the DLLs"
    trap cz_progress_done EXIT
    cz_step "Build the container image" step_image
    cz_step "Fetch ffmpeg's source" step_ffmpeg_source
    cz_step "Build ffmpeg with clang-cl" step_ffmpeg_build
    cz_step "Check the DLLs" step_ffmpeg_check
}

# ---- phase 4: the runtime ----------------------------------------------------------

# On the host: XenonRecomp is the Linux tool that has always made ppc/, and the generated
# C++ does not depend on the target. The two gates are CLAUDE.md's: zero "jump outside
# function", zero "ERROR:".
step_ppc() {
    local recomp=$XENON_ROOT/build/XenonRecomp/XenonRecomp
    [ -x "$recomp" ] || { echo "FAIL: no Linux XenonRecomp at $recomp" >&2; return 1; }
    if [ ! -e "$ROOT/assets/game/default.xex" ]; then
        [ -f "$GAME_ASSETS/game/default.xex" ] || { echo "FAIL: no game at $GAME_ASSETS/game (set CZ_GAME_ASSETS to an assets/ folder)" >&2; return 1; }
        [ -e "$ROOT/assets" ] && { echo "FAIL: $ROOT/assets exists but has no game/default.xex" >&2; return 1; }
        ln -s "$GAME_ASSETS" "$ROOT/assets"
        echo "linked assets/ -> $GAME_ASSETS"
    fi
    mkdir -p "$ROOT/ppc"   # XenonRecomp segfaults in fwrite without it
    local log=$CACHE/xenonrecomp.log
    (cd "$ROOT/config" && "$recomp" CaseZero.toml "$XENON_ROOT/XenonUtils/ppc_context.h") > "$log" 2>&1 \
        || { tail -20 "$log"; return 1; }
    tail -3 "$log"
    local jumps errors n
    jumps=$(grep -c "jump outside function" "$log") || true
    errors=$(grep -c "ERROR:" "$log") || true
    n=$(ls "$ROOT/ppc" | wc -l)
    echo "ppc/: $n files; 'jump outside function': $jumps; 'ERROR:': $errors"
    [ "$jumps" = 0 ] && [ "$errors" = 0 ] || { echo "FAIL: XenonRecomp's gates" >&2; return 1; }
}

# The runtime's container: the worktree at /src (ppc/ inside it), the sibling checkouts
# read-only where the configure flags name them, ccache in the cache.
in_runtime_image() {
    mkdir -p "$CACHE/home" "$CACHE/ccache"
    "${CZ_RUN[@]}" --rm -u "$(id -u):$(id -g)" \
        -e HOME=/cache/home -e CZ_WINSYSROOT=/winsysroot \
        -e CCACHE_DIR=/cache/ccache -e CCACHE_MAXSIZE=20G -e CCACHE_BASEDIR=/src \
        -v "$ROOT:/src" -v "$CACHE:/cache" \
        -v "$XENON_ROOT:/xenon:ro" -v "$XENOS_ROOT:/xenos:ro" \
        -v "$XLIVE_ROOT:/xlive:ro" -v "$XLIVE_LAUNCHER_ROOT:/xlive_launcher:ro" \
        -v "$CACHE/$SYSROOT_DIR:/winsysroot:ro" \
        -v "$CACHE/compiler-rt:/usr/lib/llvm-$LLVM_MAJOR/lib/clang/$LLVM_MAJOR/lib/windows:ro" \
        -w /src "$IMAGE" "$@"
}

# releasing.md's Windows configure line, with each prefix where the cross build put it.
step_runtime_configure() {
    local d
    for d in "$XENOS_ROOT/XenosRecomp" "$XLIVE_ROOT/client" "$XLIVE_LAUNCHER_ROOT/overlay" "$CACHE/xenon-build/XenonUtils" "$DEPS/ffmpeg-lgpl/bin"; do
        [ -d "$d" ] || { echo "FAIL: no $d" >&2; return 1; }
    done
    in_runtime_image cmake -S runtime -B /cache/runtime-build -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE=/src/tools/release/windows-cross/clang-cl.cmake \
        -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
        -DXENON_ROOT=/xenon -DXENON_BUILD=/cache/xenon-build -DXENOS_ROOT=/xenos \
        -DXLIVE_ROOT=/xlive -DXLIVE_LAUNCHER_ROOT=/xlive_launcher \
        -DCMAKE_PREFIX_PATH="/cache/deps/SDL2-$SDL2_VERSION" -DCZ_SDL2_PREFIX="/cache/deps/SDL2-$SDL2_VERSION" \
        -DCZ_FFMPEG_PREFIX=/cache/deps/ffmpeg-lgpl \
        -DVulkan_INCLUDE_DIR=/cache/deps/vulkan/include -DVulkan_LIBRARY=/cache/deps/vulkan/lib/vulkan-1.lib \
        -DCURL_INCLUDE_DIR="/cache/deps/curl-$CURL_BUILD-win64-mingw/include" \
        -DCURL_LIBRARY="/cache/deps/curl-$CURL_BUILD-win64-mingw/lib/libcurl.dll.a" \
        -DCZ_SPLIT_DEBUG=OFF -DCZ_BUNDLE_RPATH=OFF
}

# -k 0 so one run lists every failure (windows-build-setup.md §6). Only the runtime
# target: the test programs beside it are not part of the release. CZ_RUNTIME_CLEAN=1
# cleans the build directory first, so every object is asked of ccache (a release builds
# from the tag, and this is how to see what the cache saves).
step_runtime_build() {
    in_runtime_image bash -c '
        ccache -z >/dev/null
        [ "'"${CZ_RUNTIME_CLEAN:-}"'" = 1 ] && cmake --build /cache/runtime-build --target clean
        cmake --build /cache/runtime-build --target cz_runtime -- -k 0; rc=$?
        ccache -s | sed -n "1,12p"
        exit $rc'
}

# What the packager will refuse: an exe whose version block is not VERSION, and imports
# that are neither staged nor Windows' own. The allowed list is what the zip stages
# (release_package_windows.ps1) plus the driver's vulkan-1.dll; everything else must be a
# system DLL, which a Linux machine can only name, so they are listed for reading.
step_runtime_check() {
    local version
    version=$(head -1 "$ROOT/VERSION" | tr -d '[:space:]')
    in_runtime_image bash -c '
        set -e
        exe=/cache/runtime-build/cz_runtime.exe
        [ -f "$exe" ] || { echo "FAIL: no $exe"; exit 1; }
        file "$exe"
        ls -l "$exe"
        v=$(strings -el "$exe" | grep -A1 -x ProductVersion | tail -1)
        echo "ProductVersion: $v (VERSION: '"$version"')"
        [ "$v" = "'"$version"'" ] || { echo "FAIL: the version block does not match VERSION"; exit 1; }
        echo "imports:"
        llvm-readobj --coff-imports "$exe" | sed -n "s/^ *Name: \(.*\.dll\)$/\1/Ip" | sort -fu | sed "s/^/    /"'
}

# --smoke under Wine with the zip's DLLs beside the exe. It proves the image links and
# every generated symbol resolves; Wine is not the player's loader (plan §6), so the
# Windows PC run stays the gate.
step_runtime_smoke() {
    local run=$CACHE/runtime-run f
    mkdir -p "$run"
    cp "$CACHE/runtime-build/cz_runtime.exe" "$DEPS/SDL2-$SDL2_VERSION/lib/x64/SDL2.dll" \
        "$DEPS/curl-$CURL_BUILD-win64-mingw/bin/libcurl-x64.dll" "$DEPS/dxc/dxcompiler.dll" \
        "$DEPS/ffmpeg-lgpl/bin/avcodec-62.dll" "$DEPS/ffmpeg-lgpl/bin/avutil-60.dll" "$run/"
    for f in $REDIST_DLLS; do cp "$CACHE/redist/$f" "$run/"; done
    in_image bash -c '
        export WINEDEBUG=-all WINEPREFIX=/cache/home/wine
        export WINEDLLOVERRIDES="vcruntime140,vcruntime140_1,msvcp140,msvcp140_2,msvcp140_atomic_wait=n"
        Xvfb :99 -screen 0 1280x720x24 -nolisten tcp >/dev/null 2>&1 &
        for i in $(seq 50); do [ -e /tmp/.X11-unix/X99 ] && break; sleep 0.1; done
        out=$(DISPLAY=:99 timeout 300 wine /cache/runtime-run/cz_runtime.exe --smoke 2>&1); rc=$?
        echo "$out" | tail -15
        echo "exit code $rc"
        [ $rc = 0 ] && echo "$out" | grep -q "OK: every generated symbol resolved"'
}

phase_runtime() {
    need_phase0
    local f
    for f in "$CACHE/xenon-build/XenonUtils/XenonUtils.lib" "$DEPS/ffmpeg-lgpl/bin/avcodec-62.dll" "$DEPS/vulkan/lib/vulkan-1.lib"; do
        [ -f "$f" ] || cz_die "no $f: run phases 1 to 3 first (deps, xenon, ffmpeg)"
    done
    cz_container_init
    cz_progress_init "$CACHE/progress.html" "Windows cross build, phase 4: cz_runtime.exe" \
        "Build the container image" \
        "Regenerate ppc/ (XenonRecomp)" \
        "Configure the runtime" \
        "Build cz_runtime.exe" \
        "Check the exe's version and imports" \
        "Run --smoke under Wine"
    trap cz_progress_done EXIT
    cz_step "Build the container image" step_image
    cz_step "Regenerate ppc/ (XenonRecomp)" step_ppc
    cz_step "Configure the runtime" step_runtime_configure
    cz_step "Build cz_runtime.exe" step_runtime_build
    cz_step "Check the exe's version and imports" step_runtime_check
    cz_step "Run --smoke under Wine" step_runtime_smoke
}

# ---- phase 5: the zip -----------------------------------------------------------------

step_package() {
    in_image bash tools/release_package_windows_cross.sh
}

# What the zip holds, listed for reading, and the native layout's top folder.
step_package_list() {
    local zip=$ROOT/dist-wincross/CaseZeroRecompForward-windows-x86_64.zip
    unzip -l "$zip" | awk 'NR > 3 && $4 != "" { print $1, $4 }' | grep -v -- "----" |
        sed 's|CaseZeroRecompForward/||' | grep -vE '^[0-9]+ (kbm_chips|pad_chips/[a-z]+)/.+\.dxt$' | sed 's/^/    /'
    echo "    (plus $(unzip -l "$zip" | grep -c '\.dxt$') .dxt icons)"
    unzip -l "$zip" | awk 'NR > 3 { print $4 }' | grep -v '^CaseZeroRecompForward/' | grep -qv '^$' &&
        { echo "FAIL: an entry outside the top folder CaseZeroRecompForward/" >&2; return 1; }
    cat "$zip.sha256"
}

phase_package() {
    need_phase0
    [ -f "$CACHE/runtime-build/cz_runtime.exe" ] || cz_die "no cz_runtime.exe: run phase 4 first ($0 runtime)"
    cz_container_init
    cz_progress_init "$CACHE/progress.html" "Windows cross build, phase 5: the zip" \
        "Build the container image" \
        "Stage, check and zip" \
        "List the zip"
    trap cz_progress_done EXIT
    cz_step "Build the container image" step_image
    cz_step "Stage, check and zip" step_package
    cz_step "List the zip" step_package_list
}

case ${1:-} in
    package) phase_package ;;
    runtime) phase_runtime ;;
    probe) phase_probe ;;
    deps) phase_deps ;;
    xenon) phase_xenon ;;
    ffmpeg) phase_ffmpeg ;;
    *) echo "usage: $0 probe|deps|xenon|ffmpeg|runtime|package" >&2; exit 2 ;;
esac
