#!/bin/bash
set -eu
base="$(cd "$(dirname "$0")" && pwd)"
cd "$base/source"
export HOME="$base/home" CFFIXED_USER_HOME="$base/home"
scons platform=macos arch=arm64 target=template_debug production=no optimize=debug disable_path_overrides=no debug_symbols=no vulkan=no opengl3=no metal=no angle=no accesskit=no modules_enabled_by_default=no module_gdscript_enabled=yes module_jolt_physics_enabled=yes module_text_server_fb_enabled=yes module_godot_physics_2d_enabled=yes disable_navigation_2d=yes disable_navigation_3d=yes disable_xr=yes scu_build=yes scu_limit=10 -j6 > "$base/$1.log" 2>&1 || { tail -25 "$base/$1.log";exit 1; }
cp bin/godot.macos.template_debug.arm64 "$base/bins/$1"
tail -8 "$base/$1.log"
