#!/bin/bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
os=$1
src=$2
B=cross/$os/$(basename "$src")
case "$os" in
 Linux) triple=x86_64-linux-musl ;;
 Windows) triple=x86_64-windows-gnu ;;
esac
C=$(command -v zig)
cmake -S "$src/Build" -B "$B" -G Ninja -DCMAKE_SYSTEM_NAME=$os -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
 "-DCMAKE_CXX_COMPILER=$C;c++;-target;$triple" "-DCMAKE_C_COMPILER=$C;cc;-target;$triple" \
 -DCMAKE_AR="$here/zig-ar" -DCMAKE_RANLIB="$here/zig-ranlib" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
 -DCMAKE_BUILD_TYPE=Release -DTARGET_UNIT_TESTS=ON -DTARGET_HELLO_WORLD=OFF -DTARGET_SAMPLES=OFF -DTARGET_VIEWER=OFF -DTARGET_PERFORMANCE_TEST=OFF -DENABLE_ALL_WARNINGS=OFF \
 -DCROSS_PLATFORM_DETERMINISTIC=ON -DGENERATE_DEBUG_SYMBOLS=OFF -DINTERPROCEDURAL_OPTIMIZATION=OFF \
 -DJPH_USE_MTL=OFF -DJPH_USE_VK=OFF -DJPH_USE_DX12=OFF -DJPH_USE_WGPU=OFF \
 -DUSE_SSE4_1=OFF -DUSE_SSE4_2=OFF -DUSE_AVX=OFF -DUSE_AVX2=OFF -DUSE_LZCNT=OFF -DUSE_TZCNT=OFF -DUSE_F16C=OFF -DUSE_FMADD=OFF
cmake --build "$B" --target UnitTests -j "${JOBS:-2}"
