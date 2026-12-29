#!/bin/bash
# bash replay.sh /path/to/probes/build.py NEW_OUTPUT BUILD [BUILD ...]
set -euo pipefail
d=$(cd "$(dirname "$0")" && pwd)
builder=$1
out=$2
shift 2
test "$#" -gt 0
mkdir "$out"
names=()
for b in "$@"; do names+=("$(basename "$b")"); done
for p in skew oblique; do
    python3.12 -B "$builder" "$out/$p" "$d/$p.cpp" "$@"
done
cd "$out"
for n in "${names[@]}"; do
    "skew/$n" > "$n.tsv"
    "oblique/$n" > "oblique-$n.tsv"
done
python3.12 -B "$d/summarize.py" "${names[@]}" | tee summary.tsv
