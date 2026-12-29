#!/bin/bash
set -euo pipefail
# Run from this directory, using an adjacent probes/build.py or BUILD_PY.
build_py=${BUILD_PY:-../../probes/build.py}
dest=$1
shift
mkdir -p "$dest"
python3.12 -B "$build_py" "$dest/bin" listener.cpp "$@"
for t in "$dest"/bin/*; do
    "$t" > "$dest/${t##*/}.tsv"
done
python3.12 -B summary.py "$dest" "$dest/evidence"
