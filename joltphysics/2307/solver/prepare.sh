#!/bin/bash
# Applies the optional solver series. Patch 69 is opt-in even at the latest stop.
set -euo pipefail
root=$(cd "$(dirname "$0")" && pwd)
tree=$1
last=${2:-71}
extra=${3:-}
case "$last" in 56|59|60|61|62|63|64|65|66|67|68|70|71) ;; *) echo 'Unknown stopping point' >&2; exit 2;; esac
if [[ -n "$extra" && "$extra" != --with-69 ]]; then echo 'Use --with-69 for the listener fallback.' >&2; exit 2; fi
if [[ "$extra" = --with-69 && "$last" -lt 70 ]]; then echo 'Choose 70 or 71 when including patch 69.' >&2; exit 2; fi
for p in "$root"/patches/*.patch; do
    f=$(basename "$p")
    if [[ $f = 70-* && $extra = --with-69 ]]; then
        git -C "$tree" apply --whitespace=error "$root"/optional/69-*.patch
    fi
    git -C "$tree" apply --whitespace=error "$p"
    if [[ "$f" = "$last"-* ]]; then exit 0; fi
done
exit 1
