#!/usr/bin/env bash
# Assemble the Windows release zip on Linux: the twin of tools/release_package_windows.ps1
# (docs/windows-cross-build-plan.md §5, phase 5), run inside the cross-build container by
# `tools/release_build_windows_cross.sh` (its package step, tools/release/windows-cross/steps.sh).
#
# WHY A TWIN AND NOT THE SAME SCRIPT. The PowerShell packager needs four things only a
# Windows PC has: vcvars' VCToolsRedistDir, dumpbin, the PE version reader behind
# Get-Item's VersionInfo, and a System32 to tell Windows' own DLLs from missing ones, plus
# a native loader for the --smoke gate. Each has a Linux stand-in here:
#   VCToolsRedistDir  the redist package phase 0 took from Microsoft's manifest
#   dumpbin           llvm-readobj --coff-imports
#   VersionInfo       the ProductVersion string in the exe's version block
#   System32          the Wine prefix's system32 (a list of Windows' DLL names; it also
#                     holds Wine's own msvcp140 and vulkan-1, which are judged first)
#   the loader        Wine, with the staged MSVC runtime preferred over Wine's
# Everything else is the PowerShell script's steps in its order, with its checks, so the
# two zips hold the same files. Keep them in step: a change to one is a change to both.
#
# The text files it writes match what Windows PowerShell 5.1 writes: CRLF line ends, a
# final CRLF, and a UTF-8 BOM on THIRD_PARTY.md (Set-Content -Encoding utf8 adds one).
#
# Paths come from the environment, defaulting to the container's mounts. The two whose
# folder names hold a version have no default: a copy of the version here once would have
# shipped the old DLL after steps.sh moved to a new one.
#   CZ_PKG_BUILD   /cache/runtime-build-<id>     CZ_PKG_OUT     /src/dist-wincross
#   CZ_PKG_SDL2    required                      CZ_PKG_FFMPEG  /cache/deps/ffmpeg-lgpl
#   CZ_PKG_DXC     /cache/deps/dxc               CZ_PKG_CURL    required
#   CZ_PKG_REDIST  /cache/redist                 WINEPREFIX     /cache/home/wine
#   CZ_PKG_NO_WINE=1   skip the --smoke run under Wine
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
BUILD=${CZ_PKG_BUILD:-/cache/runtime-build-${CZ_CHECKOUT_ID:?set by tools/release_build_windows_cross.sh}}
OUT=${CZ_PKG_OUT:-$ROOT/dist-wincross}
SDL2=${CZ_PKG_SDL2:?set by steps.sh, which pins the version}
FFMPEG=${CZ_PKG_FFMPEG:-/cache/deps/ffmpeg-lgpl}
DXC=${CZ_PKG_DXC:-/cache/deps/dxc}
CURL=${CZ_PKG_CURL:?set by steps.sh, which pins the version}
REDIST=${CZ_PKG_REDIST:-/cache/redist}
export WINEPREFIX=${WINEPREFIX:-/cache/home/wine}
NAME=CaseZeroRecompForward
VERSION=$(head -1 "$ROOT/VERSION" | tr -d '[:space:]')
STAGE=$OUT/$NAME

fail() { echo "FAIL: $*" >&2; exit 1; }

# Write stdin as Windows PowerShell's Set-Content would: CRLF, ending with one.
crlf() { sed -e 's/\r$//' -e 's/$/\r/'; }

exe=$BUILD/cz_runtime.exe
[ -f "$exe" ] || fail "no executable at $exe - build the runtime first (tools/release_build_windows_cross.sh)"

echo "==> Case Zero Recomp Forward $VERSION, staging $STAGE"
# The native packager preserves a play copy's assets here, because its stage doubles as
# one on the build PC. This stage is never played from, so it is simply rebuilt; refuse
# one that looks played, rather than delete someone's game.
if [ -d "$STAGE/assets/game" ] || [ -d "$STAGE/assets/save" ]; then
    fail "$STAGE/assets holds a game or a save; move it away first"
fi
rm -rf "$STAGE"
mkdir -p "$STAGE/tools" "$STAGE/assets/package"

cp "$exe" "$STAGE/"
# The version details Windows shows for the exe (runtime/host/cz_runtime.rc.in).
exe_version=$(strings -el "$exe" | grep -A1 -x ProductVersion | tail -1)
[ "$exe_version" = "$VERSION" ] || fail "the exe says version '$exe_version', VERSION says $VERSION - configure and build again"

# The DLLs, each from the tree phases 1 and 3 built. A hand-written list, as in the
# native script; the gate at the end RUNS the staged exe.
copy_dll() {   # src why
    [ -f "$1" ] || fail "missing $1 ($2)"
    cp "$1" "$STAGE/"
    printf '    %-20s %8s KB  %s\n' "$(basename "$1")" "$(( ($(stat -c%s "$1") + 512) / 1024 ))" "$2"
}
sdl_dll=$SDL2/bin/SDL2.dll
[ -f "$sdl_dll" ] || sdl_dll=$SDL2/lib/x64/SDL2.dll
copy_dll "$sdl_dll" "SDL2 (real, not sdl2-compat)"
copy_dll "$FFMPEG/bin/avcodec-62.dll" "ffmpeg LGPL, xma only"
copy_dll "$FFMPEG/bin/avutil-60.dll" "ffmpeg LGPL"
copy_dll "$DXC/dxcompiler.dll" "DXC - the shader translator dlopens it"
copy_dll "$CURL/bin/libcurl-x64.dll" "libcurl (curl-for-win), libxlive's HTTPS"

# THE LICENCE CHECK: ffmpeg embeds its configure line in the DLL.
ff=$(strings "$STAGE/avcodec-62.dll")
# Here-strings, not echo | grep -q: the strings are far larger than a pipe, and grep
# leaving at the first match would kill echo with SIGPIPE and fail the pipe (pipefail).
if grep -qE -- "--enable-(gpl|nonfree)" <<< "$ff"; then fail "$FFMPEG holds a GPL or non-free ffmpeg; it must not ship"; fi
grep -q -- "--disable-everything" <<< "$ff" ||
    fail "$FFMPEG is not the XMA-only build (no --disable-everything): tools/build_ffmpeg_lgpl.sh"

# LICENSE.CURL: curl's licence and those of the libraries linked into the DLL, one per
# dep/ folder except trurl, a separate program. A folder without a licence stops the package.
# As the native script writes it: the parts joined by CRLF, each licence file's bytes as
# they are, no final newline. Folders and files in NTFS order (case-insensitive).
[ -f "$CURL/COPYING.txt" ] || fail "no COPYING.txt in $CURL (the curl-for-win archive's licence)"
ndeps=$(python3 -I - "$CURL" "$STAGE/LICENSE.CURL" <<'PY'
import os, re, sys
curl, out = sys.argv[1], sys.argv[2]
rule = "=" * 78
text = lambda p: open(p, "rb").read().decode("utf-8")
parts = ["libcurl-x64.dll is curl-for-win's build of libcurl. It contains the libraries below,",
         "each under its own licence.", "", rule, "curl", rule, "", text(os.path.join(curl, "COPYING.txt"))]
dep = os.path.join(curl, "dep")
dirs = sorted((d for d in os.listdir(dep) if os.path.isdir(os.path.join(dep, d)) and d != "trurl"), key=str.lower) if os.path.isdir(dep) else []
for d in dirs:
    files = sorted((f for f in os.listdir(os.path.join(dep, d)) if os.path.isfile(os.path.join(dep, d, f))), key=str.lower)
    lic = [f for f in files if re.match(r"(COPYING|LICENSE)", f, re.I)]
    if not lic:
        sys.exit(f"no licence file in {os.path.join(dep, d)}")
    parts += ["", rule, d, rule, "", text(os.path.join(dep, d, lic[0]))]
open(out, "wb").write("\r\n".join(parts).encode("utf-8"))
print(len(dirs))
PY
) || fail "LICENSE.CURL"
[ "$ndeps" -gt 0 ] || fail "no dep/ folders in $CURL - unpack the whole curl-for-win archive"
printf '    %-20s          curl and %d libraries inside it\n' "LICENSE.CURL" "$ndeps"

# The MSVC runtime, from Microsoft's redist package (phase 0), never from a system folder.
for f in vcruntime140.dll vcruntime140_1.dll msvcp140.dll msvcp140_2.dll msvcp140_atomic_wait.dll; do
    [ -f "$REDIST/$f" ] || fail "no $f in $REDIST (phase 0's redist step)"
    cp "$REDIST/$f" "$STAGE/"
    printf '    %-20s          MSVC runtime redist\n' "$f"
done

# THE IMPORTS --smoke CANNOT JUDGE. Every staged binary's imports must be staged too, or be
# Windows' own; vulkan-1.dll comes with the GPU driver. The order of the tests is the
# native script's: an MSVC runtime name not staged is missing even though Wine has one.
# Wine's own copies of Windows' DLLs, as installed: read from the package's folder, not a
# booted prefix, so the check needs no Wine run (which Rosetta may not manage, CZ_PKG_NO_WINE).
sys32=${CZ_PKG_WINE_DLLS:-/usr/lib/x86_64-linux-gnu/wine/x86_64-windows}
[ -f "$sys32/kernel32.dll" ] || fail "no Wine DLL folder at $sys32 to read Windows' DLL names from"
# Each listing is read once, lower-cased, and searched from a here-string: `ls | grep -q`
# under pipefail fails whenever grep stops early and ls dies of SIGPIPE, which reported
# KERNEL32.dll as missing (seen 2026-12-29).
sys_names=$(ls "$sys32" | tr 'A-Z' 'a-z')
stage_names=$(ls "$STAGE" | tr 'A-Z' 'a-z')
missing=""
seen=0
for bin in "$STAGE"/*.exe "$STAGE"/*.dll; do
    imports=$(llvm-readobj --coff-imports "$bin" | sed -n 's/^ *Name: \([^ ]*\.[dD][lL][lL]\)$/\1/p' | sort -fu)
    [ -n "$imports" ] || fail "llvm-readobj listed no imports for $(basename "$bin"); the check did not run"
    for i in $imports; do
        seen=$((seen + 1))
        lower=$(echo "$i" | tr 'A-Z' 'a-z')
        grep -qxF "$lower" <<< "$stage_names" && continue
        case $lower in
            msvcp*|vcruntime*|concrt*|vcomp*|mfc*) missing="$missing; $(basename "$bin") needs $i, which is not staged" ;;
            api-ms-win-*|ext-ms-*|vulkan-1.dll) ;;
            *) grep -qxF "$lower" <<< "$sys_names" || missing="$missing; $(basename "$bin") needs $i, which is neither staged nor part of Windows" ;;
        esac
    done
done
[ -z "$missing" ] || fail "${missing#; }"
echo "    imports: $seen checked, none missing from the stage"

# The pre-warm seed and the vertex-shader recipes, header-checked as in the native script.
python3 -I - "$ROOT/tools/release/prewarm.keys" "$ROOT/tools/release/vs_recipes.bin" <<'PY' || fail "a release blob failed its header check"
import struct, sys
pk = open(sys.argv[1], "rb").read()
magic, ver, n = struct.unpack_from("<III", pk, 0)
if magic != 0x5750435A or ver != 1 or n == 0 or len(pk) != 12 + n * 56:
    sys.exit(f"prewarm.keys failed its header check (magic={magic} ver={ver} n={n} len={len(pk)})")
print(f"    {'prewarm.keys':<20}          pre-warm seed, {n} keys")
vr = open(sys.argv[2], "rb").read()
magic, ver, n = struct.unpack_from("<III", vr, 0)
off, i = 12, 0
while i < n and off + 24 <= len(vr):
    off += 24 + struct.unpack_from("<I", vr, off + 20)[0] * 8
    i += 1
if magic != 0x5256435A or ver != 1 or n == 0 or off != len(vr):
    sys.exit(f"vs_recipes.bin failed its header check (magic={magic} ver={ver} n={n} end={off} len={len(vr)})")
print(f"    {'vs_recipes.bin':<20}          vertex-shader recipes, {n}")
PY
cp "$ROOT/tools/release/prewarm.keys" "$ROOT/tools/release/vs_recipes.bin" "$STAGE/"

# The key-cap chips (26) and the other pads' buttons (2 x 18): all of each or refuse.
n=$(find "$ROOT/tools/release/kbm_chips" -maxdepth 1 -name '*.dxt' | wc -l)
[ "$n" = 26 ] || fail "tools/release/kbm_chips has $n of 26 chip blobs"
mkdir -p "$STAGE/kbm_chips"
cp "$ROOT"/tools/release/kbm_chips/*.dxt "$STAGE/kbm_chips/"
printf '    %-20s          26 key-cap prompt icons (our art)\n' "kbm_chips/"
for layout in playstation nintendo; do
    n=$(find "$ROOT/tools/release/pad_chips/$layout" -maxdepth 1 -name '*.dxt' | wc -l)
    [ "$n" = 18 ] || fail "tools/release/pad_chips/$layout has $n of 18 button icons"
    mkdir -p "$STAGE/pad_chips/$layout"
    cp "$ROOT"/tools/release/pad_chips/$layout/*.dxt "$STAGE/pad_chips/$layout/"
done
printf '    %-20s          2 x 18 controller button icons (our art)\n' "pad_chips/"

cp "$ROOT/tools/extract_stfs.py" "$STAGE/tools/"
cp "$ROOT/LICENSE" "$ROOT/CHANGELOG.md" "$ROOT/tools/release/README.md" "$ROOT/recomplauncher.json" "$STAGE/"
cp "$ROOT/tools/licenses/LICENSE.DXC.txt" "$STAGE/LICENSE.DXC"
cp "$ROOT/tools/licenses/LICENSE.XENIA.txt" "$STAGE/LICENSE.XENIA"
# Get-Content of two files piped to Set-Content: their lines, CRLF, one final CRLF.
cat "$ROOT/runtime/thirdparty/imgui/LICENSE.txt" "$ROOT/runtime/thirdparty/imgui/LICENSE-PARTS.txt" | crlf > "$STAGE/LICENSE.imgui"
sh "$ROOT/tools/licenses/rl_achievements.sh" | crlf > "$STAGE/LICENSE.rl_achievements"

# Same defaults contract as Linux: applied by main.cpp only for variables the environment
# leaves unset.
crlf > "$STAGE/cz_defaults.env" <<'EOF'
# Defaults for a shipped build. KEY=VALUE, one per line, # comments.
# Anything you set in the environment overrides these.
CZ_VKDRAW=1
CZ_LAUNCHER=1
EOF

crlf > "$STAGE/assets/package/PUT_YOUR_GAME_HERE.txt" <<'EOF'
Put your own copy of the Dead Rising 2: Case Zero XBLA package in this directory.

It is one file of about 825 MB with no extension. A folder that contains it works too: the
runtime looks recursively.

This build ships no game data and cannot supply it. Nothing else goes in this
directory; the unpacked files are written to ..\game\ on first run.
EOF

# THIRD_PARTY.md, the native script's table. It names this script as its generator.
{
    printf '\xef\xbb\xbf'
    crlf <<'EOF'
# Third-party components in this build

Generated by `tools/release_package_windows_cross.sh` from the libraries staged beside
the executable. Do not edit by hand.

| component | licence | how it is here |
|---|---|---|
| XenonRecomp / XenosRecomp (hedge-dev) | MIT | the recompiled image and the translated shaders are their output |
| SDL2 | zlib | `SDL2.dll` beside the executable |
| ffmpeg - libavcodec, libavutil | LGPL 2.1 or later | `avcodec-62.dll` / `avutil-60.dll`; built from unmodified upstream 8.1.2 with GPL parts disabled, xma1+xma2 only (recipe: `tools/build_ffmpeg_lgpl.sh`); dynamically linked and replaceable |
| DirectX Shader Compiler (DXC) | University of Illinois/NCSA | `dxcompiler.dll`, loaded at run time to translate shaders; licence in `LICENSE.DXC` |
| MSVC runtime | Microsoft redistributable | `vcruntime140*.dll`, `msvcp140*.dll` from the build toolchain's redist |
| o1heap | MIT | compiled in (the guest heaps) |
| SIMDe | MIT | compiled in (the guest VMX unit) |
| miniz (Rich Geldreich, RAD Game Tools) | public domain / unlicense | compiled in (the PNG writer of the F8/F9 bug-report capture) |
| Xenia (Ben Vanik) | BSD 3-Clause | the packed-mip layout rule in the renderer follows its `GetPackedMipOffset`; licence in `LICENSE.XENIA` |
| Dear ImGui (Omar Cornut) | MIT | compiled in (the live tuning panel, for development); licence in `LICENSE.imgui` |
| Recomp Achievements (Ripalda), with rcheevos (RetroAchievements) and cJSON (Dave Gamble) | Recomp Achievements License 1.1; MIT; MIT | compiled in (tells RecompLauncher which achievements were earned); licences in `LICENSE.rl_achievements` |
| Vulkan loader | Apache 2.0 | NOT bundled - the GPU driver supplies it |
| XenonLive client library (libxlive) | see the XenonLive repository | compiled in: the account, achievements, friends and co-op sessions over the XenonLive service |
| curl (libcurl) | curl licence (MIT-style) | `libcurl-x64.dll` beside the executable (curl-for-win); its licence and those of the TLS, HTTP/2, SSH and compression libraries inside it are in `LICENSE.CURL` |
EOF
} > "$STAGE/THIRD_PARTY.md"

# THE GATE THAT RUNS THE STAGED EXE, under Wine with the staged MSVC runtime preferred.
# It proves the image links and every symbol resolves from the stage; the Windows PC run
# proves Windows' loader accepts it.
# Needs a display (tools/release/windows-cross/steps.sh starts Xvfb). CZ_PKG_NO_WINE=1
# skips it, loudly: for a host whose emulation cannot run Wine.
echo "==> gate: --smoke on the STAGED executable (Wine)"
if [ "${CZ_PKG_NO_WINE:-}" = 1 ]; then
    echo "    SKIPPED (CZ_WINE=0): the zip has not been run at all; the Windows PC run must pass"
else
    export WINEDEBUG=-all
    export WINEDLLOVERRIDES="vcruntime140,vcruntime140_1,msvcp140,msvcp140_2,msvcp140_atomic_wait=n"
    [ -n "${DISPLAY:-}" ] || fail "no DISPLAY: Wine reaches Vulkan only through X11 (run under Xvfb)"
    smoke=$(cd "$STAGE" && timeout 300 wine ./cz_runtime.exe --smoke 2>&1) || true
    echo "$smoke" | tail -3 | sed 's/^/    /'
    grep -q "OK: every generated symbol resolved" <<< "$smoke" ||
        fail "the staged executable did not pass --smoke (under Rosetta, try CZ_WINE=0)"
fi

echo "==> archive"
zip=$OUT/$NAME-windows-x86_64.zip
rm -f "$zip"
# The runtime writes its log beside its data root, which for the stage IS the stage.
rm -f "$STAGE"/cz_runtime.log "$STAGE"/cz_runtime.log.1 "$STAGE"/cz_diag.txt "$STAGE"/cz_diag.txt.1
# -X: no Unix owners or extra timestamps; -D: no folder entries. Compress-Archive writes
# neither. It does write backslashes as separators (a Windows PowerShell 5.1 defect that
# unzip warns about); this zip uses the forward slashes the format specifies.
(cd "$OUT" && zip -q -r -X -D "$(basename "$zip")" "$NAME")
hash=$(sha256sum "$zip" | cut -d' ' -f1)
echo "$hash  $(basename "$zip")" | crlf > "$zip.sha256"
printf '    %s  %s MB\n' "$(basename "$zip")" "$(( ($(stat -c%s "$zip") + 524288) / 1048576 ))"
echo "    sha256 $hash"
echo ""
echo "==> NEXT: the one check this script cannot make - unzip it on a Windows PC without the"
echo "    dev tree and watch the first-run flow."
