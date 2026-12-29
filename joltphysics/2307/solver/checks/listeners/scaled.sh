#!/bin/bash
set -euo pipefail
build_py=${BUILD_PY:-../../probes/build.py}
dest=$1; shift
mkdir -p "$dest"
python3.12 -B "$build_py" "$dest/bin" listener.cpp "$@"
for t in "$dest"/bin/*; do
    for w in 0 1 2 3 4 5; do
        "$t" "$w" > "$dest/${t##*/}-wrap$w.tsv"
    done
done
python3.12 -B summary.py "$dest" "$dest/evidence"
