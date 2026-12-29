#!/bin/bash
# Supply a trusted Release build, then a new output path.
set -euo pipefail
cd "$(dirname "$0")"
build=$1
out=$2
mkdir "$out"
export NT=1
unset CHECK WMAX ONLY TRACE SHOW
for probe in capedge sweep_exact zerogap cutoff;do
    python3 -B ../../sharp/build.py "$out/$probe" "$probe.cpp" "$build"
done
run() {
    local program=$1 name=$2
    shift 2
    "$out/$program/$(basename "$build")" "$@" >"$out/$name.txt" 2>&1
}
run capedge capsule 12 1
run sweep_exact endpoints
run zerogap gaps 6000 5
run cutoff scale 4 7000 472 .05 1
run cutoff boundary 3 8000 471 .05 1
