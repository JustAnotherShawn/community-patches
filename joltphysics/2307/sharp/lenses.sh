#!/bin/bash
# Run from this folder with the Release build and a new output directory.
set -euo pipefail
build=$1
out=$2
mkdir "$out"
python3 -B build.py "$out/bin" polycast.cpp "$build"
DUMP=1 FIRST=15 LAST=17 "$out/bin/$(basename "$build")" 4000 1 >"$out/lenses.txt"
awk 'NF!=7 || length($5)!=5 {exit 2} $5!="00000" {bad++} END{print NR,"judged,",bad+0,"flagged"; if(NR==0 || bad)exit 1}' "$out/lenses.txt"
shasum -a 256 <"$out/lenses.txt"
