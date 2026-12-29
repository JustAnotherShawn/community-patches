#!/bin/bash
# Run a stage in a disposable lab. Instructions in REPLAY.md.
set -euo pipefail
K=$(cd "$(dirname "$0")" && pwd)
P=$K/probes
C=$K/checks
: "${LAB:?Set LAB to a fresh directory}"
mkdir -p "$LAB"
cd "$LAB"
export PYTHONDONTWRITEBYTECODE=1
mkdir -p src build bin logs results lab
py() { python3.12 -B "$@"; }
newbuild() {
    local b=$1 kind=full last=0
    case "$b" in
        stock) kind=stock ;; public) ;;
        alone) kind=stock; last=66 ;; final-alone) kind=stock; last=71 ;;
        final|no69) last=71 ;; no63) last=71 ;;
        s*) last=${b#s} ;; *) return 2 ;;
    esac
    bash "$K/../prepare.sh" "$REPO" "src/$b" "$kind"
    if [[ $last = 71 && $b != no69 ]]; then
        bash "$K/prepare.sh" "src/$b" "$last" --with-69
    elif [[ $last -gt 0 ]]; then
        bash "$K/prepare.sh" "src/$b" "$last"
    fi
    if [[ "$b" == no63 ]]; then git -C src/no63 apply --whitespace=error -R "$K"/patches/63-*.patch; fi
    bash "$K/../build-mac.sh" "src/$b" "build/$b" release >"logs/$b.txt" 2>&1
    tail -3 "logs/$b.txt"
}
case "${1:-help}" in
 build)
    : "${REPO:?Set REPO to the absolute path of the local pinned Jolt repository}"
    shift
    for b in "$@"; do newbuild "$b"; done ;;
 screen)
    py "$P/build.py" bin/stairs "$P/stairs.cpp" build/{stock,public,s59,s63,s64,s65,s66,no69,final}
    py "$C/matrix.py" 0 stock public s59 s63 s64 s65 s66 >logs/screen.log
    for o in 2000 4000; do py "$C/matrix.py" "$o" s64 s66 >>logs/screen.log; done
    for o in 0 2000 4000; do
       py "$C/matrix.py" "$o" final >>logs/screen.log
       py "$C/matrix.py" "$o" no69 >>logs/screen.log
       py "$P/compare.py" "results/no69-new-$o.tsv" "raw/$o" s66 "raw/$o" no69 "raw/$o" final >"results/opt-$o.tsv"
       py "$P/compare.py" "results/final-new-$o.tsv" "raw/$o" s64 "raw/$o" s66 "raw/$o" final >"results/final-screen-$o.tsv"
       cat "results/screen-$o.tsv" "results/final-screen-$o.tsv"
    done
    py "$P/seam.py" lab/seam bin/stairs/s63 bin/stairs/s66 >results/seam.tsv
    py "$P/split.py" bin/stairs/{s66,final} >results/split.tsv ;;
 controls)
    py "$C/red.py" >results/red.tsv
    for b in s66 no69 final alone final-alone; do
        py "$P/history/compare.py" build/$b >results/history-$b.txt
        test "$(grep -c '^Replay.*PASS' results/history-$b.txt)" = 10
    done
    py "$P/compile.py" bin/probes build/{s64,s66,final}
    py "$P/crowd.py" lab/grid bin/probes/{s64,s66,final} >results/grid.txt
    for b in s66 final; do
        py "$P/joint.py" bin/probes/s64/joint bin/probes/$b/joint >results/joint-$b.tsv
        py "$P/capacity/run.py" build/$b lab/plates-$b >results/plates-$b.txt
        py "$P/fast/replay.py" lab/casts-$b build/s59 build/$b
        py "$P/fast/predict.py" lab/casts-$b >results/predict-$b.txt
    done
    py "$P/capacity/run.py" build/no69 lab/plates-no69 >results/plates-no69.txt
    py "$P/fast/phase.py" lab/phase build/{s66,final}
    for b in s66 final; do py "$P/fast/oracle.py" lab/phase/phase.tsv "$b" >results/oracle-$b.txt; done
    py "$P/ledges/run.py" lab/ledges build/{stock,public,s64,s65,s66,no69,final} >results/ledges.tsv
    py "$C/checkmiss.py" lab/ledges/{stock,public,s64,s65,s66,no69,final}/default/ledge.txt >results/misses.tsv ;;
 extras)
    for p in spin joints tiles; do
        py "$P/build.py" bin/$p "$C/tiles/$p.cpp" build/{stock,public,s64,s65,s66,final}
    done
    for b in stock public s64 s65 s66 final; do
        bin/spin/$b >results/spin-$b.txt
        bin/joints/$b >results/joints-$b.txt
    done
    for b in s64 s66 final; do
        for seed in 1 709 912; do
            suffix=-$seed
            if [[ $seed == 1 && $b != final ]]; then suffix=; fi
            NT=2 bin/tiles/$b 10000 "$seed" 360 >"results/tiles-$b$suffix.raw"
        done
    done
    py "$C/tilecompare.py" results >results/tiles-delta.tsv 2>results/tiles-counts.txt
    bash "$C/edges/replay.sh" "$P/build.py" lab/edges build/{stock,public,s59,s63,s64,s65,s66,s67,final}
    py "$P/build.py" bin/width "$C/tolerance/width.cpp" build/{stock,alone,final-alone,s64,s66,final}
    for b in stock alone final-alone s64 s66 final; do bin/width/$b >lab/width-$b.txt; done
    py "$C/tolerance/summary.py" stock=lab/width-stock.txt alone66=lab/width-alone.txt alone71=lab/width-final-alone.txt s64=lab/width-s64.txt s66=lab/width-s66.txt final=lab/width-final.txt >results/width.tsv
    mkdir lab/layouts
    py "$P/build.py" bin/layout "$C/layouts/layout.cpp" build/{stock,public,s64,s65,s66,no69,final}
    for b in stock public s64 s65 s66 no69 final; do bin/layout/$b >lab/layouts/$b.tsv; done
    cmp lab/layouts/{no69,final}.tsv
    py "$C/layouts/summarize.py" lab/layouts
    root=$PWD
    (cd "$C/listeners" && BUILD_PY="$P/build.py" bash run.sh "$root/lab/listeners" "$root"/build/{stock,public,s59,s64,s65,s66,no69,final})
    (cd "$C/listeners" && BUILD_PY="$P/build.py" bash scaled.sh "$root/lab/scaled" "$root"/build/{s66,no69,final}) ;;
 variants)
    for b in s66 no69 final; do
        for m in single double; do bash "$K/../build-mac.sh" "src/$b" "build/$b-$m" "$m" >"logs/$b-$m.txt" 2>&1; done
        CXXFLAGS="-fsanitize=address -fno-omit-frame-pointer -DJPH_ENABLE_ASSERTS" LDFLAGS=-fsanitize=address bash "$K/../build-mac.sh" src/$b build/$b-asan release >logs/$b-asan.txt 2>&1
        py "$P/scenes.py" "build/$b" "lab/scenes-$b" "src/$b"
    done ;;
 time)
    py "$P/build.py" bin/perf "$C/perf/plates.cpp" build/{s66,no69,final}
    py "$C/perf/bench.py" bin/perf/{s66,no69,final} >results/plate-time.tsv
    py "$P/cost.py" bin/probes/{s64,s66,final} >results/grid-time.tsv ;;
 *) echo 'Choose build, screen, controls, extras, variants or time. See REPLAY.md.' >&2; exit 2;;
esac
