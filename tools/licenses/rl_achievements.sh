#!/bin/sh
# Prints the licences of runtime/thirdparty/rl_achievements and of the two libraries inside it, as
# one text for a download. The packaging scripts call it.
cd "$(dirname "$0")/../../runtime/thirdparty/rl_achievements" || exit 1
for f in LICENSE.txt third_party/rcheevos/LICENSE third_party/cjson/LICENSE; do
    cat "$f" || exit 1
    echo
done
