#!/usr/bin/env bash
# Fetch what a CI build needs beside this repository: the two recompilers at their pinned
# upstream commits with patches/ applied, and the XenonLive client library.
#
# WHY IT EXISTS. The workflow used to carry its own flattened copy of the recompiler
# patches. It went stale (it lacked XenonRecomp 0014 to 0018) and nothing said so. patches/
# is what a release is built with, so CI applies exactly that. The commits are read from the
# table in patches/README.md, so they are written down once.
#
# Usage:  tools/ci/fetch_deps.sh DIR      # makes DIR/XenonRecomp, XenosRecomp and XenonLive
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
[ $# -eq 1 ] || { echo "usage: $0 DIR" >&2; exit 2; }
mkdir -p "$1"
DEPS=$(cd "$1" && pwd)

# XenonLive has no patches here. The commit is the one the releases are built with.
XENONLIVE=134d49b96f42a85323134a9af436dddfa987a7ea

recompiler() {
    local name=$1 base
    base=$(sed -n "s/^| \`$name\/\` |.*| \`\([0-9a-f]\{40\}\)\` |.*/\1/p" "$ROOT/patches/README.md")
    [ -n "$base" ] || { echo "FAIL: patches/README.md names no base commit for $name" >&2; return 1; }
    # autocrlf off: on a Windows runner the checkout would get CRLF and no patch would apply.
    git clone -q -c core.autocrlf=false "https://github.com/hedge-dev/$name" "$DEPS/$name" &&
    git -C "$DEPS/$name" checkout -q "$base" &&
    git -C "$DEPS/$name" submodule update -q --init --recursive --jobs 4 &&
    git -C "$DEPS/$name" -c user.name=ci -c user.email=ci@localhost am -q "$ROOT/patches/$name"/*.patch &&
    echo "$name: ${base:0:7} and $(git -C "$DEPS/$name" rev-list --count "$base..HEAD") patches"
}
xenonlive() {
    git clone -q https://github.com/wivi514/XenonLive "$DEPS/XenonLive" &&
    git -C "$DEPS/XenonLive" checkout -q "$XENONLIVE" &&
    git -C "$DEPS/XenonLive" submodule update -q --init --recursive &&
    echo "XenonLive: ${XENONLIVE:0:7}"
}

# All three at once. `wait PID` returns that job's own status, so none can fail unseen.
recompiler XenonRecomp & a=$!
recompiler XenosRecomp & b=$!
xenonlive & c=$!
bad=0
for job in $a $b $c; do wait "$job" || bad=1; done
[ $bad = 0 ] || { echo "FAIL: a dependency could not be fetched" >&2; exit 1; }
