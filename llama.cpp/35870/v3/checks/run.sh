#!/bin/sh
# Rebuild stock and v3 in a new temporary directory on macOS.
# Optionally supply a local git checkout and the downloaded v3 patch.
set -eu
here=$(CDPATH='' cd "$(dirname "$0")" && pwd)
source=${1:-https://github.com/ggml-org/llama.cpp.git}
temp=$(mktemp -d "${TMPDIR:-/tmp}/ggml-check.XXXXXX")
echo "Working in $temp"
if [ -n "${2:-}" ]; then
    cp "$2" "$temp/v3.patch"
else
    curl -fLsS https://github.com/user-attachments/files/36842791/false-sharing-fixes-v3.patch -o "$temp/v3.patch"
fi
git init -q "$temp/src"
git -C "$temp/src" fetch -q --depth=1 "$source" 7b923e60af99239b876f33c192b736623ab573cf
cd "$temp"
echo '7b49dda2c15254a032198584bcbd1407ae330ef913b9898ce795915cd5573395  v3.patch' | shasum -a 256 -c -
git -C src -c core.autocrlf=false checkout --detach FETCH_HEAD
git -C src apply --check "$temp/v3.patch"
cmake -S src -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON -DGGML_NATIVE=ON \
 -DGGML_METAL=OFF -DGGML_ACCELERATE=OFF -DGGML_BLAS=OFF -DGGML_OPENMP=OFF \
 -DGGML_CCACHE=OFF -DLLAMA_BUILD_SERVER=OFF -DLLAMA_BUILD_TESTS=OFF \
 -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_OPENSSL=OFF
for variant in stock v3; do
    if [ "$variant" = v3 ]; then git -C src apply "$temp/v3.patch"; fi
    cmake --build build --target ggml --parallel 5
    for test in check nonuniform count-equal check128 probe uniform ../attention/bench; do
        c++ -std=c++17 -O2 -Isrc/ggml/include "$here/$test.cpp" -o "${test##*/}" \
          -Lbuild/bin -Wl,-rpath,"$PWD/build/bin" -lggml -lggml-cpu -lggml-base
    done
    for i in $(seq 1 60); do ./check; done > "$variant.txt"
    ./count-equal > "$variant-count.txt"
    ./check128 > "$variant-128.txt"
    ./nonuniform > "$variant.csv"
    # Both stock and v3 leave the contiguous worker totals at the front.
    ./uniform 1 > "$variant-uniform.csv"
    ./probe 1 > "$variant-probe.csv" 2> "$variant.grad"
    # 'stock' selects the fixed-stride, non-instrumented benchmark interface.
    for t in 4 8;do ./bench stock "$t" "$variant-$t.bin" > "$variant-$t.csv"; done
done
for suffix in .txt -count.txt -128.txt .csv -uniform.csv -probe.csv .grad -4.bin -8.bin; do
    cmp "stock$suffix" "v3$suffix"
    echo "Matched $suffix"
done
rm stock.grad v3.grad
