#!/usr/bin/env bash
# Draws cz_runtime.icns, the Mac app's icon, from cz_runtime.svg. Run it on a Mac when the art
# changes and commit the result, so that packaging a release needs neither tool.
#
# The art is a full square. A Mac icon is a rounded tile of 824 px in a 1024 px canvas, and
# recent versions of macOS put any other shape on a grey tile of their own.
#
# Usage:  tools/release/icon/make_icns.sh        needs rsvg-convert (brew install librsvg)
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
command -v rsvg-convert >/dev/null || { echo "FAIL: no rsvg-convert (brew install librsvg)" >&2; exit 1; }
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

{
    echo '<svg xmlns="http://www.w3.org/2000/svg" width="1024" height="1024" viewBox="0 0 1024 1024">'
    echo '<clipPath id="macTile"><rect x="100" y="100" width="824" height="824" rx="185" ry="185"/></clipPath>'
    echo '<g clip-path="url(#macTile)"><svg x="100" y="100" width="824" height="824" viewBox="0 0 1024 1024" xmlns:xlink="http://www.w3.org/1999/xlink">'
    sed '1{/^<?xml/d;}' "$HERE/cz_runtime.svg" | sed '1s/<svg[^>]*>//'
    echo '</g></svg>'
} > "$WORK/tile.svg"

SET=$WORK/cz_runtime.iconset
mkdir "$SET"
for n in 16 32 128 256 512; do
    rsvg-convert -w "$n" -h "$n" "$WORK/tile.svg" -o "$SET/icon_${n}x${n}.png"
    rsvg-convert -w $((n * 2)) -h $((n * 2)) "$WORK/tile.svg" -o "$SET/icon_${n}x${n}@2x.png"
done
iconutil -c icns "$SET" -o "$HERE/cz_runtime.icns"
echo "$HERE/cz_runtime.icns: $(($(stat -f%z "$HERE/cz_runtime.icns") / 1024)) KB"
