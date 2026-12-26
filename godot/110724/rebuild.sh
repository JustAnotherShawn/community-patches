#!/bin/bash
# Start in a fresh copy of the Godot test directory. Use a dedicated source tree.
set -eu
cd "$(dirname "$0")"
[ ! -e source ] && [ ! -e godot-4.7.2-stable ] || { echo "Use a fresh directory without an existing source tree."; exit 1; }
mkdir -p home bins
if [ ! -e adapt.patch ]; then python3 prepare.py; fi
echo 'c08c31f115cc83dae22228c6033764855629063424f0ed3e2338de65d7c2550b  adapt.patch' | shasum -a 256 -c -
if [ ! -e godot.tar.gz ]; then
    curl -fsSL https://codeload.github.com/godotengine/godot/tar.gz/refs/tags/4.7.2-stable -o godot.tar.gz
fi
echo 'e954996374cbd1cb5d72e0e3781cc537408e6ce73b010b12c6c2f308a820690a  godot.tar.gz' | shasum -a 256 -c -
tar xzf godot.tar.gz
mv godot-4.7.2-stable source
apply_patch_files() { (cd source && patch -p1 < ../adapt.patch); }
original_files() { tar -xzf godot.tar.gz -C source --strip-components 1 godot-4.7.2-stable/modules/jolt_physics/spaces/jolt_job_system.{h,cpp}; }
apply_patch_files
bash build.sh patched
original_files
bash build.sh stock
python3 instrument.py source
bash build.sh trace-stock
original_files
apply_patch_files
python3 instrument.py source
bash build.sh trace-patched
original_files
