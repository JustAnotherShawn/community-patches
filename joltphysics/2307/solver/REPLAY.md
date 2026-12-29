# Replay the contact solver tests

Use a fresh lab and a trusted local Jolt repository containing `bd5911a095b58335f9774da7184e71af47b2545d`. The build step uses `git archive`. No checkout, commit or remote operation is needed. The native tests used Apple M5, macOS arm64, Apple Clang 21, CMake 3.31, Ninja and Python 3.12. Keep the whole [2307 folder](../) together. Run from `joltphysics/2307/solver` with those tools on PATH and Python assertions enabled. Probe helpers use the compiler commands of your local builds.

## Compare the listener option first

```bash
shasum -a 256 -c --quiet SHA256SUMS
export REPO=/absolute/path/to/JoltPhysics
export LAB=$(mktemp -d)
echo "$LAB"
bash replay.sh build no69 final
(cd checks/listeners && bash run.sh "$LAB/pair" "$LAB/build/no69" "$LAB/build/final")
cat "$LAB/pair/evidence/summary.tsv"
python3.12 -B probes/build.py "$LAB/plate-bins" checks/perf/plates.cpp "$LAB/build/no69" "$LAB/build/final"
python3.12 -B checks/perf/bench.py "$LAB/plate-bins/no69" "$LAB/plate-bins/final"
```

Expect 850 and 851 Release tests, respectively. In the listener output, sum the reduced rows ending in `_ok_8` for sensorB, massB, lateB and toggleB. These cover immediate sensor or zero-mass settings, disabling a persisted contact after three frames, and toggles. The four checks give 0/32 without 69 and 32/32 with it. Rerun timing on an idle machine.

For source-only inspection, use one of the following on its own fresh export. The baseline comprises 01, 02 and 03. The optional solver starts with 56, then 59–68, 70 and 71. The historical numbering is intentional.

```bash
bash ../prepare.sh "$REPO" "$LAB/default-tree" full
bash prepare.sh "$LAB/default-tree" 71

bash ../prepare.sh "$REPO" "$LAB/with-listener" full
bash prepare.sh "$LAB/with-listener" 71 --with-69
```

The `--with-69` option inserts `optional/69-disabled-plate-support.patch` between 68 and 70. To test 66 exactly, pass 66 as the stopping point. Use the files in [patches](patches/) in order. The later unit test hunks were rebased onto the preceding tests. Patch 63 remains a separable LinearCast change. To omit it from a completed tree, reverse only that patch with `git -C "$LAB/default-tree" apply -R --whitespace=error "$PWD"/patches/63-*.patch`.

## Full native replay

If you just built no69 and final above, continue in the same lab. Otherwise first run the setup and build lines through `bash replay.sh build no69 final`. Use each stage once. The scripts preserve raw logs and do not overwrite preexisting build trees.

```bash
bash replay.sh build stock public s59 s63 s64 s65 s66 s67 alone final-alone
bash replay.sh screen
bash replay.sh controls
bash replay.sh extras
bash replay.sh variants
bash replay.sh time
```

- **screen** runs the pinned groups plus two offset seed sets. `JOBS` controls concurrency and defaults to three. The first block has 51,744 judged inputs on each build. The holdouts use offsets 2,000 and 4,000. The extra controls run on s64, s66, no69 and final. The raw file names contain the build, test and seed. An existing raw log is reused in that lab. Always use a new lab after changing source. The summaries are in `$LAB/results`. Reproduce one trajectory with `python3.12 -B probes/one.py "$LAB/bin/stairs/s66" lockednarrow 1 6 178`.
- **controls** relinks the added tests against earlier libraries as negative controls, runs the ten historical fixtures, capacity, crowd, joint, phase, rotated cast and ledge checks, and verifies the missed inputs and absent callbacks by identity. A row labeled FAIL in `red.tsv` is expected against the earlier library. Compare results as well as exit codes.
- **extras** runs the spin and joint layouts, the long-tile cases, the width comparison, the edge probes, and the listener and scale variations. `s67` corresponds to `guard` in the saved edge table. `wrap0` is unscaled and `wrap1` through `wrap5` are defined in `checks/listeners/listener.cpp`. In listener traces, A, B and C use bits 1, 2 and 4. A zero validate mask can indicate a cache hit.
- **variants** builds deterministic single, deterministic double with assertions, and AddressSanitizer with assertions. The scene probe compares one and maximum worker counts per precision. The saved hashes cover s66 and final, with s64 as the reference. The replay also runs these scenes on no69.
- **time** needs the probes from controls. The plate benchmark keeps eight plates awake, warms up 120 ticks, then times 800 more. The grid benchmark times the last 120 of 240 ticks. Both use seven measured runs after a discarded pass. Exact timings will vary.

For a direct CCD comparison use a separate copy with only 63 reversed on 66. Run after building s66.

```bash
cp -R "$LAB/src/s66" "$LAB/src/no63-on66"
git -C "$LAB/src/no63-on66" apply -R --whitespace=error "$PWD"/patches/63-*.patch
bash ../build-mac.sh "$LAB/src/no63-on66" "$LAB/build/no63-on66" release
python3.12 -B probes/fast/replay.py "$LAB/isolated" "$LAB/build/no63-on66" "$LAB/build/s66"
diff -u evidence/ccd/isolated-63-pairs.tsv "$LAB/isolated/pairs.tsv"
```

The phase helper's built-in reference starts on 59. The isolated comparison therefore prints DIFFERS for pairs. Its separate reference above should match. The rotated comparison matches both baselines. No defaults were changed in Jolt.

## Cross-checks

Optional, using Zig 0.14.1 and Blink revision `5d4016be77e8b9284dbf0e73e46b07d3a0484624` on PATH. The artifacts are local Linux x86-64 musl executables and Windows x86-64 GNU object files. The latter were not linked or executed. Use the interpreter setting `-jm`. JIT results varied with the launch environment. The emulation evidence does not establish native Intel behavior.

```bash
KIT=$PWD
cd "$LAB"
chmod +x "$KIT/checks/platform/zig-ar" "$KIT/checks/platform/zig-ranlib"
for b in s66 final
do
  bash "$KIT/checks/platform/target.sh" Linux "src/$b"
  bash "$KIT/checks/platform/windows.sh" "$b"
done
python3.12 -B "$KIT/checks/platform/check.py" "$KIT/patches" cross/Linux/s66/UnitTests 66
python3.12 -B "$KIT/checks/platform/check.py" "$KIT/patches" cross/Linux/final/UnitTests 71 --with-69
```

This builds the Linux targets from scratch. The original all-in interpreter replay recompiled the two changed translation units and relinked them against the matching through-66 Linux build. The kit contains source, patches and evidence only.
