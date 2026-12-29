#!/bin/bash
# Build a separate directory from an already prepared checkout on Apple Silicon.
set -euo pipefail
src=$(cd "$1" && pwd)
build=$2
mode=${3:-double}
case "$mode" in
  release) config=Release; deterministic=OFF; double=OFF; asserts=OFF; warnings=OFF ;;
  single) config=Distribution; deterministic=ON; double=OFF; asserts=OFF; warnings=ON ;;
  double) config=Release; deterministic=ON; double=ON; asserts=ON; warnings=OFF ;;
  *) echo 'Use release, single or double' >&2; exit 2 ;;
esac
if [[ -e "$build" ]]; then echo "Use a new build directory" >&2; exit 2; fi
cmake -G Ninja -S "$src/Build" -B "$build" -DCMAKE_BUILD_TYPE="$config" \
  "-DCMAKE_EXE_LINKER_FLAGS=-framework CoreFoundation" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DTARGET_HELLO_WORLD=OFF -DTARGET_SAMPLES=OFF -DTARGET_VIEWER=OFF \
  -DTARGET_PERFORMANCE_TEST=ON -DTARGET_UNIT_TESTS=ON -DENABLE_ALL_WARNINGS="$warnings" \
  -DGENERATE_DEBUG_SYMBOLS=OFF -DINTERPROCEDURAL_OPTIMIZATION=OFF \
  -DJPH_USE_MTL=OFF -DJPH_USE_VK=OFF -DJPH_USE_DX12=OFF -DJPH_USE_WGPU=OFF \
  -DCROSS_PLATFORM_DETERMINISTIC="$deterministic" -DDOUBLE_PRECISION="$double" -DUSE_ASSERTS="$asserts"
cmake --build "$build" --parallel 5 --target PerformanceTest UnitTests
testexe="$build/UnitTests.app/Contents/MacOS/UnitTests"
if [[ ! -x "$testexe" ]]; then testexe="$build/UnitTests"; fi
"$testexe" --no-colors
