#!/usr/bin/env bash
# The steps of the Windows cross build, run INSIDE the container, one per call:
#   bash tools/release/windows-cross/steps.sh <step>
# tools/release_build_windows_cross.sh runs them in order on the host, with the progress page.
#
# WHY THEY ARE IN THE CONTAINER. The host may be a Mac, whose bash is 3.2 and whose tar,
# date and sed are BSD's, with no zstd or sha256sum. Here everything is GNU, so the host
# only needs Docker (or podman), git, and its own XenonRecomp for ppc/.
#
# Where things are (the driver mounts them):
#   /src      the repository                      /cache    the named cache volume
#   /xenon    XenonRecomp (read-only)             /xenos    XenosRecomp (read-only)
#   /xlive    XenonLive (read-only)               /xlive_launcher  XenonLive_Launcher (read-only)
#   /game     the unpacked game (read-only, a release run only)
# Every download is pinned by SHA-256, and every step that is done already says so and
# returns, so a rerun costs what changed.
#
#   CZ_WINE=0             skip the Wine runs (each says so); the Windows PC run is the gate anyway
#   CZ_RUNTIME_CLEAN=1    clean the runtime's build directory first
#   CZ_CHECKOUT_ID, CZ_XENON_ID   set by the driver: which checkouts /src and /xenon are
set -euo pipefail

ROOT=/src
HERE=$ROOT/tools/release/windows-cross
CACHE=/cache
DEPS=$CACHE/deps
DL=$CACHE/downloads
WINE_ON=${CZ_WINE:-1}

# Pins. The CRT and SDK match the Windows build laptop (windows-build-setup.md §3: VC143,
# SDK 22621). compiler-rt comes from LLVM's own Windows release of the image's major;
# apt.llvm.org may be a point release ahead, and the builtins' ABI is stable across those.
LLVM_MAJOR=23
LLVM_WIN_VERSION=23.1.7
LLVM_WIN_ARCHIVE=clang+llvm-$LLVM_WIN_VERSION-x86_64-pc-windows-msvc.tar.zst
# Recorded from the first download (2026-12-29); LLVM publishes signatures, not plain
# checksums, for this archive.
LLVM_WIN_SHA256=525654af41500b4ead89a02f1657d23fc1351ffb3950a936155fd19bf77c5322
SDK_VERSION=10.0.22621
# The versions the Windows build laptop uses (windows-build-setup.md, releasing.md),
# hashes recorded from the first download (2026-12-29).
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
FFMPEG_VERSION=8.1.2
FFMPEG_SHA256=464beb5e7bf0c311e68b45ae2f04e9cc2af88851abb4082231742a74d97b524c
SDL2_DIR=$DEPS/SDL2-$SDL2_VERSION
VULKAN_DIR=$DEPS/vulkan-$VULKAN_VERSION
# One build tree per checkout. Every checkout is mounted at /src, and Ninja rebuilds a file
# only when it is NEWER than its object: after another checkout's build, a file that differs
# but is older would keep the other checkout's object, under this checkout's build string
# (tried 2026-12-29: "ninja: no work to do"). The driver names each by its host path. The
# price: a checkout's first build gets no ccache hits, because ccache hashes the build
# tree's path (it lies outside CCACHE_BASEDIR); 0 of 339 hits, 13 minutes here.
RUNTIME_BUILD=$CACHE/runtime-build-${CZ_CHECKOUT_ID:?set by tools/release_build_windows_cross.sh}
XENON_BUILD=$CACHE/xenon-build-${CZ_XENON_ID:?set by tools/release_build_windows_cross.sh}
CURL_DIR=$DEPS/curl-$CURL_BUILD-win64-mingw

# The five MSVC runtime DLLs the zip ships (release_package_windows.ps1).
REDIST_DLLS="vcruntime140.dll vcruntime140_1.dll msvcp140.dll msvcp140_2.dll msvcp140_atomic_wait.dll"
# Wine has builtin copies of them, and its 9.0 msvcp140_2 lacks __std_smf_hypot3 (seen
# 2026-12-29), so Wine is told to load the files beside the exe first. That also makes
# each Wine run a check of the DLLs the zip carries, not of Wine's.
export WINEDEBUG=-all WINEPREFIX=$CACHE/home/wine
export WINEDLLOVERRIDES="vcruntime140,vcruntime140_1,msvcp140,msvcp140_2,msvcp140_atomic_wait=n"

fail() { echo "FAIL: $*" >&2; exit 1; }

# Does the output of a command ($2...) contain the pattern $1 (grep -E)? Never `cmd | grep -q`:
# under pipefail, grep stopping at the first match kills cmd with SIGPIPE and the pipe fails
# on a match (the XenonUtils /MD check, seen 2026-12-29).
has() { local pat=$1 out; shift; out=$("$@") || return 1; grep -qE -- "$pat" <<< "$out"; }

# Download $1 to downloads/$2 once, and check it against $3.
fetch() {
    mkdir -p "$DL"
    [ -f "$DL/$2" ] || { curl -fL --retry 3 -o "$DL/$2.part" "$1" && mv "$DL/$2.part" "$DL/$2"; }
    local got
    got=$(sha256sum "$DL/$2" | cut -d' ' -f1)
    [ "$got" = "$3" ] || fail "$2 is $got, expected $3"
    echo "sha256 $got  $2 (pinned)"
}

# Wine reaches Vulkan only through its X11 driver, so every Wine run has a display.
# Xvfb is started by hand, not through xvfb-run: as the container's first process
# xvfb-run never sees Xvfb's ready signal and waits forever (seen 2026-12-29).
start_xvfb() {
    Xvfb :99 -screen 0 1280x720x24 -nolisten tcp >/dev/null 2>&1 &
    local i
    for i in $(seq 100); do [ -e /tmp/.X11-unix/X99 ] && break; sleep 0.1; done
    [ -e /tmp/.X11-unix/X99 ] || fail "Xvfb did not start"
    export DISPLAY=:99
    [ -d "$WINEPREFIX" ] || wineboot --init 2>/dev/null
}

wine_skipped() {
    [ "$WINE_ON" = 0 ] || return 1
    echo "SKIPPED (CZ_WINE=0): $1. The run on a Windows PC still has to pass."
}

# What every object is made with: the compiler, the flags in the toolchain file, and the CRT
# and SDK. Ninja tracks none of the three.
toolchain_id() {
    # Read whole, then cut: `clang-cl --version | head -1` can fail under pipefail.
    local v
    v=$(clang-cl --version)
    echo "${v%%$'\n'*}; $(sha256sum "$HERE/clang-cl.cmake" | cut -c1-16); $(cat "$CACHE/winsysroot/.cz-done")"
}

# Keep the build tree $1 only if this toolchain made it. Otherwise it would mix objects of
# two compilers, and CMAKE_*_FLAGS_INIT applies only to a tree's first configure. ccache keeps
# this cheap when only the tree was lost.
own_tree() {
    local id
    id=$(toolchain_id)
    [ "$(cat "$1/.cz-toolchain" 2>/dev/null)" != "$id" ] || return 0
    [ ! -d "$1" ] || echo "made with another toolchain, starting again: $1"
    rm -rf "$1" && mkdir -p "$1"
    echo "$id" > "$1/.cz-toolchain"
}

# ---- the toolchain: Microsoft's CRT and SDK, compiler-rt, the redistributable ----------

# xwin downloads the CRT and SDK from Microsoft's own package manifest. The driver asks
# for CZ_ACCEPT_MS_LICENSE=1 before it gets here. --preserve-ms-arch-notation keeps
# Microsoft's `x64` folder names, which is where /winsysroot looks (xwin's default
# `x86_64` leaves lld-link with no kernel32.lib); the case links stay on, because the
# runtime includes both <windows.h> and <Windows.h>.
step_xwin() {
    local out=$CACHE/winsysroot stamp
    # A stamp, not a marker: a new SDK pin or a new xwin in the image lays it out again.
    stamp="sdk $SDK_VERSION, $(xwin --version)"
    case $(cat "$out/.cz-done" 2>/dev/null) in
        "$stamp"*) echo "laid out already: $(cat "$out/.cz-done")"; return 0 ;;
    esac
    rm -f "$CACHE/redist/.cz-done"   # its CRT version follows the layout's
    rm -rf "$out"
    xwin --accept-license --cache-dir "$CACHE/xwin-cache" --sdk-version "$SDK_VERSION" \
        splat --use-winsysroot-style --preserve-ms-arch-notation --output "$out"
    # The point of the volume: on a case-blind disk one of these would overwrite the other.
    [ -e "$out/Windows Kits/10/Include/$SDK_VERSION/um/windows.h" ] &&
        [ -e "$out/Windows Kits/10/Include/$SDK_VERSION/um/Windows.h" ] ||
        fail "the layout lacks windows.h or Windows.h: is /cache on a case-insensitive disk?"
    echo "$stamp, $(date -u +%FT%TZ)" > "$out/.cz-done"
    cat "$out/.cz-done"
}

step_compiler_rt() {
    local out=$CACHE/compiler-rt
    if [ "$(cat "$out/.cz-done" 2>/dev/null)" = "$LLVM_WIN_VERSION" ] && [ -f "$out/clang_rt.builtins-x86_64.lib" ]; then
        echo "LLVM $LLVM_WIN_VERSION's, extracted already"; return 0
    fi
    fetch "https://github.com/llvm/llvm-project/releases/download/llvmorg-$LLVM_WIN_VERSION/$LLVM_WIN_ARCHIVE" \
        "$LLVM_WIN_ARCHIVE" "$LLVM_WIN_SHA256"
    # Only the resource directory's Windows libraries: the builtins, and the profile
    # runtime a PGO build links (runtime/CMakeLists.txt, CZ_PPC_PGO). LLVM compresses
    # with a 1 GiB window, past zstd's default limit, hence --long=31.
    local tmp=$CACHE/compiler-rt.tmp
    rm -rf "$tmp" "$out" && mkdir -p "$tmp" "$out"
    zstd -dc --long=31 "$DL/$LLVM_WIN_ARCHIVE" | tar -x -C "$tmp" --wildcards "*/lib/clang/$LLVM_MAJOR/lib/windows/*"
    find "$tmp" -path "*/lib/windows/*.lib" -exec cp {} "$out/" \;
    rm -rf "$tmp"
    [ -f "$out/clang_rt.builtins-x86_64.lib" ] || fail "no builtins in $LLVM_WIN_ARCHIVE"
    echo "$LLVM_WIN_VERSION" > "$out/.cz-done"
    ls "$out"
}

# xwin does not lay out the redistributable, but the Visual Studio manifest it downloaded
# lists it: the CRT.Redist.X64.base package of the same version as the CRT we link, with
# its SHA-256.
step_redist() {
    local out=$CACHE/redist f crt vsman entry
    crt=$(ls "$CACHE/winsysroot/VC/Tools/MSVC")
    [ "$(echo "$crt" | wc -l)" = 1 ] || fail "expected one CRT version, found: $crt"
    if grep -qF "CRT $crt " "$out/.cz-done" 2>/dev/null; then cat "$out/.cz-done"; return 0; fi
    vsman=$(ls "$CACHE"/xwin-cache/dl/*.vsman | head -1)
    entry=$(python3 -I - "$vsman" "Microsoft.VC.$crt.CRT.Redist.X64.base" <<'PY'
import json, sys
m = json.load(open(sys.argv[1]))
hits = [p for p in m["packages"] if p["id"] == sys.argv[2]]
if len(hits) != 1 or len(hits[0].get("payloads", [])) != 1:
    sys.exit(f"{sys.argv[2]}: {len(hits)} packages in the manifest, expected one with one payload")
pl = hits[0]["payloads"][0]
print(f'{pl["url"]}|{pl["fileName"]}|{pl["sha256"].lower()}')
PY
    ) || fail "the redistributable is not in the manifest"
    local url=${entry%%|*} rest=${entry#*|}
    local name=${rest%%|*} sha=${rest##*|}
    fetch "$url" "$name" "$sha"
    rm -rf "$out" && mkdir -p "$out"
    # A .vsix is a zip; the DLLs sit under Contents/VC/Redist/MSVC/<ver>/x64/Microsoft.VC143.CRT/.
    for f in $REDIST_DLLS; do
        unzip -j -o "$DL/$name" "Contents/VC/Redist/MSVC/*/x64/Microsoft.VC143.CRT/$f" -d "$out" >/dev/null ||
            fail "$f is not in $name"
    done
    echo "$name, CRT $crt (sha256 matches the manifest)" > "$out/.cz-done"
    cat "$out/.cz-done"
}

# ---- the dependencies ----------------------------------------------------------------

step_deps() {
    mkdir -p "$DEPS"
    fetch "$SDL2_URL" "$SDL2_ZIP" "$SDL2_SHA256"
    [ -f "$SDL2_DIR/lib/x64/SDL2.dll" ] || unzip -q -o "$DL/$SDL2_ZIP" -d "$DEPS"
    # The runtime finds SDL2 through sdl2-config.cmake; the packager looks in lib/x64.
    local f
    for f in cmake/sdl2-config.cmake include/SDL.h lib/x64/SDL2.lib lib/x64/SDL2.dll; do
        [ -f "$SDL2_DIR/$f" ] || fail "no $f in $SDL2_ZIP"
    done

    fetch "$CURL_URL" "$CURL_ZIP" "$CURL_SHA256"
    [ -f "$CURL_DIR/bin/libcurl-x64.dll" ] || unzip -q -o "$DL/$CURL_ZIP" -d "$DEPS"
    for f in include/curl/curl.h lib/libcurl.dll.a bin/libcurl-x64.dll COPYING.txt; do
        [ -f "$CURL_DIR/$f" ] || fail "no $f in $CURL_ZIP"
    done
    # The packager ships one licence per library linked into the DLL (dep/*, less trurl).
    local dir n=0
    for dir in "$CURL_DIR"/dep/*/; do
        [ "$(basename "$dir")" = trurl ] && continue
        # find, not ls | grep -q: under pipefail that fails when grep stops early.
        [ -n "$(find "$dir" -maxdepth 1 -type f \( -name 'COPYING*' -o -name 'LICENSE*' \))" ] ||
            fail "no licence in $dir"
        n=$((n + 1))
    done
    echo "curl: $n libraries in dep/, each with its licence"

    # Vulkan-Headers for the headers; the import library comes from the loader's own export
    # list, so no Vulkan SDK installer is needed. vulkan-1.dll itself is the GPU driver's.
    fetch "$VULKAN_HEADERS_URL" "$VULKAN_HEADERS_TGZ" "$VULKAN_HEADERS_SHA256"
    fetch "$VULKAN_DEF_URL" "$VULKAN_DEF" "$VULKAN_DEF_SHA256"
    local vk=$VULKAN_DIR   # named by its version, so a new pin is laid out again
    if [ ! -f "$vk/lib/vulkan-1.lib" ]; then
        rm -rf "$vk" && mkdir -p "$vk/lib"
        tar -xzf "$DL/$VULKAN_HEADERS_TGZ" -C "$vk"
        mv "$vk/Vulkan-Headers-$VULKAN_VERSION/include" "$vk/include"
        rm -rf "$vk/Vulkan-Headers-$VULKAN_VERSION"
        llvm-dlltool -m i386:x86-64 -d "$DL/$VULKAN_DEF" -l "$vk/lib/vulkan-1.lib"
    fi
    n=$(llvm-nm "$vk/lib/vulkan-1.lib" | grep -c " T vk") || true
    [ "$n" -ge 200 ] || fail "vulkan-1.lib: expected the loader's 265 exports, found $n"
    echo "vulkan-1.lib: $n vk entry points"

    # DXC is the copy in the patched XenosRecomp checkout, the file the Windows build ships.
    [ -f /xenos/thirdparty/dxc-bin/bin/x64/dxcompiler.dll ] || fail "no thirdparty/dxc-bin/bin/x64/dxcompiler.dll in XenosRecomp"
    mkdir -p "$DEPS/dxc"
    cp /xenos/thirdparty/dxc-bin/bin/x64/dxcompiler.dll "$DEPS/dxc/"
    echo "sha256 $(sha256sum "$DEPS/dxc/dxcompiler.dll" | cut -d' ' -f1)  dxcompiler.dll (XenosRecomp)"

    for f in "$SDL2_DIR/lib/x64/SDL2.dll" "$CURL_DIR/bin/libcurl-x64.dll" "$DEPS/dxc/dxcompiler.dll"; do
        has "PE32\+.*x86-64" file "$f" || fail "$f is not x86-64"
    done
    echo "OK: SDL2 $SDL2_VERSION, curl $CURL_BUILD, Vulkan $VULKAN_VERSION, DXC"
}

# ---- XenonUtils, fmt, xxhash ------------------------------------------------------------

# The Windows build tree is incremental, so a rerun builds only what changed in the
# checkout. CMAKE_MSVC_RUNTIME_LIBRARY comes from the toolchain file (MultiThreadedDLL),
# which XenonRecomp's CMakeLists respects when it is set (patch 0013).
step_xenon() {
    local b=$XENON_BUILD lib
    echo "XenonRecomp: $(git -C /xenon log --oneline -1 2>/dev/null || echo "(no git history)")"
    own_tree "$b"
    [ -f "$b/build.ninja" ] || cmake -S /xenon -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$HERE/clang-cl.cmake"
    cmake --build "$b" --target XenonUtils fmt xxhash
    # Each a COFF archive for x64; the C++ two must carry the /MD mark lld-link compares
    # across the link (/failifmismatch RuntimeLibrary), or the runtime's link fails.
    for lib in XenonUtils/XenonUtils.lib thirdparty/fmt/fmt.lib thirdparty/xxHash/cmake_unofficial/xxhash.lib; do
        [ -f "$b/$lib" ] || fail "no $lib"
        has IMAGE_FILE_MACHINE_AMD64 llvm-readobj --file-headers "$b/$lib" || fail "$lib is not x64"
    done
    for lib in XenonUtils/XenonUtils.lib thirdparty/fmt/fmt.lib; do
        has "RuntimeLibrary=MD_DynamicRelease" strings "$b/$lib" || fail "$lib is not built for the DLL runtime (/MD)"
    done
    echo "OK: all three are x64, and the C++ two are /MD"
}

# ---- ffmpeg, XMA only, LGPL -------------------------------------------------------------

# Rebuilt only when the version, tools/build_ffmpeg_lgpl.sh or the toolchain changes. The script makes
# the licence check, the size of each DLL and the import check itself.
step_ffmpeg() {
    local p=$DEPS/ffmpeg-lgpl stamp
    stamp="$FFMPEG_VERSION $(sha256sum "$ROOT/tools/build_ffmpeg_lgpl.sh" "$HERE/windres.sh" | cut -c1-16 | tr '\n' ' ')$(toolchain_id)"
    if [ "$(cat "$p/.cz-stamp" 2>/dev/null)" = "$stamp" ] && [ -f "$p/bin/avcodec-62.dll" ]; then
        echo "built already ($stamp)"
    else
        mkdir -p "$CACHE/ffmpeg-work"
        fetch "https://ffmpeg.org/releases/ffmpeg-$FFMPEG_VERSION.tar.xz" "ffmpeg-$FFMPEG_VERSION.tar.xz" "$FFMPEG_SHA256"
        cp -n "$DL/ffmpeg-$FFMPEG_VERSION.tar.xz" "$CACHE/ffmpeg-work/" 2>/dev/null || true
        CZ_FFMPEG_CROSS=win64 CZ_FFMPEG_WORK=$CACHE/ffmpeg-work bash "$ROOT/tools/build_ffmpeg_lgpl.sh" "$p"
        echo "$stamp" > "$p/.cz-stamp"
    fi
    # What the packager checks, and what the runtime's CMake looks for. The import
    # libraries sit in bin/ beside the DLLs, where ffmpeg installs them for MSVC-style
    # builds; runtime/CMakeLists.txt searches lib/ and bin/.
    local f fn exports
    for f in bin/avcodec-62.dll bin/avutil-60.dll bin/avcodec.lib bin/avutil.lib include/libavcodec/avcodec.h; do
        [ -f "$p/$f" ] || fail "no $f in $p"
    done
    has "--disable-everything" strings "$p/bin/avcodec-62.dll" || fail "no --disable-everything in avcodec-62.dll"
    if has "--enable-(gpl|nonfree)" strings "$p/bin/avcodec-62.dll"; then fail "GPL or non-free"; fi
    exports=$(llvm-readobj --coff-exports "$p/bin/avcodec-62.dll" "$p/bin/avutil-60.dll" | sed -n "s/^ *Name: //p")
    for fn in avcodec_alloc_context3 avcodec_find_decoder avcodec_free_context avcodec_open2 \
              avcodec_send_packet avcodec_receive_frame av_frame_alloc av_frame_free \
              av_packet_alloc av_packet_free av_mallocz av_channel_layout_default \
              av_get_sample_fmt_name av_sample_fmt_is_planar; do
        grep -qx "$fn" <<< "$exports" || fail "$fn is not exported"
    done
    echo "OK: XMA only, LGPL, and the 14 functions the runtime calls are exported"
}

# The decoder at work: the game's own music through the runtime's decoder and the DLLs the zip
# ships, under Wine, against the same ffmpeg source built for Linux (xma_probe/). The packets
# come from the unpacked game (/game) and are never written outside this container.
step_ffmpeg_decode() {
    wine_skipped "the ffmpeg decode check" && return 0
    local ref=$DEPS/ffmpeg-reference b=$CACHE/xma-probe-build t=/tmp/xma stamp src=$HERE/xma_probe f
    stamp="$FFMPEG_VERSION $(sha256sum "$ROOT/tools/build_ffmpeg_lgpl.sh" | cut -c1-16) $(clang --version | sed -n 1p)"
    if [ "$(cat "$ref/.cz-stamp" 2>/dev/null)" != "$stamp" ]; then
        echo "building the Linux reference"
        # The image has clang and no gcc, the name configure asks for on Linux.
        mkdir -p /tmp/cc "$CACHE/ffmpeg-reference-work"
        ln -sf "$(command -v clang)" /tmp/cc/gcc
        cp -n "$DL/ffmpeg-$FFMPEG_VERSION.tar.xz" "$CACHE/ffmpeg-reference-work/" 2>/dev/null || true
        PATH=/tmp/cc:$PATH CZ_FFMPEG_WORK=$CACHE/ffmpeg-reference-work bash "$ROOT/tools/build_ffmpeg_lgpl.sh" "$ref"
        echo "$stamp" > "$ref/.cz-stamp"
    fi
    rm -rf "$b" "$t" && mkdir -p "$t"
    cmake -S "$src" -B "$b/windows" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$HERE/clang-cl.cmake" -DCZ_FFMPEG_PREFIX="$DEPS/ffmpeg-lgpl"
    cmake --build "$b/windows"
    cmake -S "$src" -B "$b/linux" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_CXX_COMPILER=clang++ -DCZ_FFMPEG_PREFIX="$ref"
    cmake --build "$b/linux"
    python3 "$ROOT/tools/big_list.py" --extract PressStartPrologue.xma --out "$t" /game/data/audio/music.big
    f=$(find "$t" -name '*PressStartPrologue.xma')
    [ -f "$f" ] || fail "no PressStartPrologue.xma in the game's music.big"
    LD_LIBRARY_PATH=$ref/lib "$b/linux/xma_probe" "$f" "$t/reference.f32"
    cp "$DEPS/ffmpeg-lgpl/bin/"av*.dll "$CACHE/redist/"*.dll "$b/windows/"
    start_xvfb
    (cd "$b/windows" && wine ./xma_probe.exe "Z:$f" "Z:$t/windows.f32")
    python3 "$src/compare.py" "$t/windows.f32" "$t/reference.f32"
}

# ---- the runtime ---------------------------------------------------------------------------

# releasing.md's Windows configure line, with each prefix where the cross build put it.
step_configure() {
    own_tree "$RUNTIME_BUILD"
    cmake -S "$ROOT/runtime" -B "$RUNTIME_BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$HERE/clang-cl.cmake" \
        -DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache \
        -DXENON_ROOT=/xenon -DXENON_BUILD="$XENON_BUILD" -DXENOS_ROOT=/xenos \
        -DXLIVE_ROOT=/xlive -DXLIVE_LAUNCHER_ROOT=/xlive_launcher \
        -DCMAKE_PREFIX_PATH="$SDL2_DIR" -DCZ_SDL2_PREFIX="$SDL2_DIR" -DSDL2_DIR="$SDL2_DIR/cmake" \
        -DCZ_FFMPEG_PREFIX="$DEPS/ffmpeg-lgpl" \
        -DVulkan_INCLUDE_DIR="$VULKAN_DIR/include" -DVulkan_LIBRARY="$VULKAN_DIR/lib/vulkan-1.lib" \
        -DCURL_INCLUDE_DIR="$CURL_DIR/include" -DCURL_LIBRARY="$CURL_DIR/lib/libcurl.dll.a" \
        -DCZ_SPLIT_DEBUG=OFF -DCZ_BUNDLE_RPATH=OFF ${CZ_CMAKE_ARGS:-}
}

# -k 0 so one run lists every failure (windows-build-setup.md §6). Only the runtime
# target: the test programs beside it are not part of the release.
step_build() {
    local rc=0
    ccache -z >/dev/null
    [ "${CZ_RUNTIME_CLEAN:-}" != 1 ] || cmake --build "$RUNTIME_BUILD" --target clean
    cmake --build "$RUNTIME_BUILD" --target cz_runtime -- -k 0 || rc=$?
    ccache -s | sed -n '1,12p'
    return $rc
}

# The version block must say VERSION. The imports are judged by the packager, against the
# files it stages and Windows' own DLLs.
step_check() {
    local exe=$RUNTIME_BUILD/cz_runtime.exe version v
    version=$(head -1 "$ROOT/VERSION" | tr -d '[:space:]')
    [ -f "$exe" ] || fail "no $exe"
    file "$exe"
    v=$(strings -el "$exe" | grep -A1 -x ProductVersion | tail -1)
    echo "ProductVersion: $v (VERSION: $version), $(($(stat -c %s "$exe") / 1048576)) MB"
    [ "$v" = "$version" ] || fail "the version block does not match VERSION"
}

# The PowerShell packager's twin. It runs --smoke on the staged exe under Wine itself.
step_package() {
    if [ "$WINE_ON" = 0 ]; then export CZ_PKG_NO_WINE=1; else start_xvfb; fi
    CZ_PKG_SDL2="$SDL2_DIR" CZ_PKG_CURL="$CURL_DIR" bash "$ROOT/tools/release_package_windows_cross.sh"
}

# ---- the probes (`probe`): what the toolchain and the dependencies can do -----------------

# A small program that uses what cz_runtime.exe uses (probe/), built, inspected, and run
# under Wine; copied to dist-wincross/ with the MSVC runtime, for a run on a Windows PC.
step_probe() {
    local b=$CACHE/probe-build exe imports need f
    rm -rf "$b"
    cmake -S "$HERE/probe" -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$HERE/clang-cl.cmake"
    cmake --build "$b"
    exe=$b/cz_cross_probe.exe
    imports=$(llvm-readobj --coff-imports "$exe" | sed -n "s/^ *Name: \(.*\.dll\)$/\1/Ip" | sort -u)
    grep -qi "^api-ms-win-core-memory" <<< "$imports" || fail "no api-ms-win-core-memory import (onecore.lib)"
    for need in msvcp140_atomic_wait.dll msvcp140_2.dll vcruntime140.dll; do
        grep -qix "$need" <<< "$imports" || fail "$need is not imported"
    done
    strings -el "$exe" | grep -A1 -x ProductVersion | tail -1 | grep -qx "0.0.1" || fail "no ProductVersion 0.0.1"
    echo "OK: imports and version block as expected"
    mkdir -p "$ROOT/dist-wincross"
    cp "$exe" "$ROOT/dist-wincross/"
    for f in $REDIST_DLLS; do cp "$CACHE/redist/$f" "$ROOT/dist-wincross/"; done
    wine_skipped "the probe under Wine" && return 0
    start_xvfb
    (cd "$ROOT/dist-wincross" && wine ./cz_cross_probe.exe)
}

# A program that links and loads SDL2, Vulkan, libcurl and DXC the way the runtime does.
step_deps_probe() {
    local b=$CACHE/deps-probe-build out=$ROOT/dist-wincross/deps f
    rm -rf "$b"
    cmake -S "$HERE/deps_probe" -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$HERE/clang-cl.cmake" -DCZ_SDL2_PREFIX="$SDL2_DIR" \
        -DVulkan_INCLUDE_DIR="$VULKAN_DIR/include" -DVulkan_LIBRARY="$VULKAN_DIR/lib/vulkan-1.lib" \
        -DCURL_INCLUDE_DIR="$CURL_DIR/include" -DCURL_LIBRARY="$CURL_DIR/lib/libcurl.dll.a"
    cmake --build "$b"
    mkdir -p "$out"
    cp "$b/cz_cross_deps_probe.exe" "$SDL2_DIR/lib/x64/SDL2.dll" "$CURL_DIR/bin/libcurl-x64.dll" "$DEPS/dxc/dxcompiler.dll" "$out/"
    for f in $REDIST_DLLS; do cp "$CACHE/redist/$f" "$out/"; done
    echo "copied to dist-wincross/deps/, for a run on a Windows PC"
    wine_skipped "the dependency probe under Wine" && return 0
    start_xvfb
    (cd "$out" && wine ./cz_cross_deps_probe.exe)
}

case ${1:-} in
    xwin|compiler_rt|redist|deps|xenon|ffmpeg|ffmpeg_decode|configure|build|check|package|probe|deps_probe) "step_$1" ;;
    *) fail "unknown step '${1:-}'" ;;
esac
