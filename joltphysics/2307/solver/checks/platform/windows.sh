#!/bin/bash
set -euo pipefail
b=$1
mkdir -p "cross/Windows/$b"
for file in Jolt/Physics/PhysicsSystem.cpp UnitTests/Physics/PhysicsTests.cpp; do
  zig c++ -target x86_64-windows-gnu -DNDEBUG -DJPH_CROSS_PLATFORM_DETERMINISTIC -DJPH_DEBUG_RENDERER -DJPH_OBJECT_LAYER_BITS=16 -DJPH_OBJECT_STREAM -DJPH_PROFILE_ENABLED -DJPH_USE_CPU_COMPUTE -I"src/$b" -I"src/$b/UnitTests" -O2 -std=c++17 -fno-rtti -fno-exceptions -ffp-contract=off -msse2 -c "src/$b/$file" -o "cross/Windows/$b/$(basename "$file").obj"
done
file cross/Windows/$b/*.obj
