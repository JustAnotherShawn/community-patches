#!/bin/sh
# Run from a clean shell with Git, CMake, Python 3.8+ and a C++17 compiler.
set -eu
here=$(CDPATH='' cd "$(dirname "$0")" && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/fa-study.XXXXXX")
echo "Results and temporary checkout in $work"
cd "$work"
git init -q
git fetch --depth=1 https://github.com/ggml-org/llama.cpp.git 7b923e60af99239b876f33c192b736623ab573cf
git checkout --detach FETCH_HEAD
git apply --check "$here/stride.patch"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON \
  -DGGML_NATIVE=ON -DGGML_METAL=OFF -DGGML_ACCELERATE=OFF -DGGML_BLAS=OFF \
  -DGGML_OPENMP=OFF -DGGML_CCACHE=OFF -DLLAMA_BUILD_SERVER=OFF \
  -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_OPENSSL=OFF
for mode in stock study; do
    if [ "$mode" = study ]; then git apply "$here/stride.patch"; fi
    cmake --build build --target ggml --parallel 4
    c++ -O3 -std=c++17 -Iggml/include "$here/bench.cpp" -o bench \
      -Lbuild/bin -Wl,-rpath,"$PWD/build/bin" -lggml -lggml-cpu -lggml-base -ldl
    for t in 4 8; do
        ./bench "$mode" "$t" "$mode-$t.bin" > "$mode-$t.csv"
        if [ "$mode" = study ]; then
            cmp "stock-$t.bin" "study-$t.bin"
            mv "study-$t.csv" "fa-$t.csv"
        fi
    done
done
python3 "$here/summary.py" "$work"
