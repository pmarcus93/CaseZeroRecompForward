#!/usr/bin/env bash
# Build every release file this machine can build, and gather them in one folder for
# tools/release_publish.sh. On an Apple Silicon Mac with Docker Desktop that is all five:
#   macOS      tools/release_build_macos.sh          natively
#   Linux      tools/release_build_linux.sh          tarball, AppImage, Steam Deck, in containers
#   Windows    tools/release_build_windows_cross.sh  the zip, cross-built in a container
# On x86-64 Linux the macOS build is skipped, with a line that says so.
#
# WHY IT EXISTS. Each platform's script stays the way to build that platform alone; this
# one fixes the order, stops at the first failure, and leaves the folder the publish
# script reads only when every build in it passed:
#   1. tools/release_check.sh, once        3. macOS (it compiles the ppc/ that 2 wrote)
#   2. Linux and the Steam Deck            4. Windows
#   5. the archives and their .sha256 files copied to dist-release/, each checked
# Nothing is uploaded: `tools/release_publish.sh dist-release` opens the draft on GitHub.
#
# Usage:  tools/release_build_all.sh [--untagged] [--skip macos|linux|windows]...
#           --untagged   a trial build, before the tag exists; not for shipping
#           --skip X     leave one platform out (repeatable)
#   CZ_RELEASE_DIR   where the files go (default dist-release). An older run's archives in it
#                    are replaced; nothing else there is touched
#   CZ_ACCEPT_MS_LICENSE=1   needed by the Windows build (its usage says why)
#   and each platform script's own variables (XENON_ROOT and the rest), passed through
#
# Written for bash 3.2, which is what macOS has.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
fail() { echo "FAIL: $*" >&2; exit 1; }
sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }

UNTAGGED=""
MAC=1; LINUX=1; WIN=1
while [ $# -gt 0 ]; do
    case $1 in
        --untagged) UNTAGGED=--untagged ;;
        --skip)
            shift
            case ${1:-} in
                macos) MAC="" ;; linux) LINUX="" ;; windows) WIN="" ;;
                *) fail "--skip takes macos, linux or windows" ;;
            esac ;;
        *) sed -n '/^# Usage:/,/^# Written/p' "$0" | sed '$d; s/^# \{0,1\}//'; exit 2 ;;
    esac
    shift
done
if [ -n "$MAC" ] && [ "$(uname -s)" != Darwin ]; then
    echo "==> macOS: skipped, it builds only on a Mac"
    MAC=""
fi
[ -n "$MAC$LINUX$WIN" ] || fail "every platform is skipped"
if [ -n "$WIN" ] && [ "${CZ_ACCEPT_MS_LICENSE:-}" != 1 ]; then
    fail "the Windows build downloads Microsoft's CRT and SDK under Microsoft's licence:
  set CZ_ACCEPT_MS_LICENSE=1 to accept it, or --skip windows"
fi
OUT=${CZ_RELEASE_DIR:-$ROOT/dist-release}
step() { echo; echo "######## [$((SECONDS / 60)) min] $*"; }

step "tools/release_check.sh $UNTAGGED"
tools/release_check.sh $UNTAGGED

NAME=CaseZeroRecompForward
FILES=""
if [ -n "$LINUX" ]; then
    step "Linux and the Steam Deck"
    tools/release_build_linux.sh $UNTAGGED
    FILES="$FILES dist/$NAME-linux-x86_64.tar.zst dist/$NAME-linux-x86_64.AppImage dist-steamdeck/$NAME-steamdeck-x86_64.tar.gz"
fi
if [ -n "$MAC" ]; then
    step "macOS"
    [ -n "$LINUX" ] || echo "    (ppc/ is not regenerated without the Linux build: it compiles the ppc/ that is there)"
    tools/release_build_macos.sh
    FILES="$FILES dist/$NAME-macos-arm64.zip"
fi
if [ -n "$WIN" ]; then
    step "Windows"
    tools/release_build_windows_cross.sh $UNTAGGED
    FILES="$FILES dist-wincross/$NAME-windows-x86_64.zip"
fi

step "gathering into $OUT"
mkdir -p "$OUT"
# An older run's files go, so a platform skipped now cannot leave its old archive behind.
# Only these names: CZ_RELEASE_DIR may be a folder that holds other things.
for f in linux-x86_64.tar.zst linux-x86_64.AppImage steamdeck-x86_64.tar.gz macos-arm64.zip windows-x86_64.zip; do
    rm -f "$OUT/$NAME-$f" "$OUT/$NAME-$f.sha256"
done
for f in $FILES; do
    [ -f "$f" ] && [ -f "$f.sha256" ] || fail "no $f and its .sha256"
    [ "$(awk 'NR==1 {print tolower($1)}' "$f.sha256" | tr -d '\r')" = "$(sha "$f")" ] || fail "$f does not match its .sha256"
    cp "$f" "$f.sha256" "$OUT/"
    printf '    %-48s %4d MB\n' "$(basename "$f")" $(($(wc -c < "$f") / 1048576))
done
echo
[ -z "$UNTAGGED" ] || echo "==> A TRIAL (--untagged): these files are not a release."
echo "==> Before publishing: play each one (the gates have no GPU, no sound and no controller)."
echo "    Then: tools/release_publish.sh $(basename "$OUT")$( [ -n "$MAC" ] && [ -n "$LINUX" ] && [ -n "$WIN" ] || echo ' --partial')"
