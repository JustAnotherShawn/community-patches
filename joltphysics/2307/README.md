# Jolt Physics | How can 1.5 metres of overlap disappear?

Swap the order of a box and a capsule. One call reports about 1.5 m of penetration. The other misses the collision. [Run the one-test reproducer](history/README.md) or [get the test alone](history/capsule-test-only.patch). It changes no engine code.

We started with [#2307](https://github.com/jrouwe/JoltPhysics/issues/2307) and [clime-alertviz's proposed sphere fix in #2308](https://github.com/jrouwe/JoltPhysics/pull/2308). Their change fixes both supplied sphere cases. The capsule miss appeared in a separate pose we found while testing it. The [parent passes, the code change fails, and the subsequent hash update still fails](history/README.md). We also found older problems in stock Jolt, including two missed floor casts present as far back as v5.3.0 in our sample.

## What to try

| File | Purpose |
| --- | --- |
| [01 · Original proposal](patches/01-2308-source.patch) | The Jolt and UnitTests changes from db80c26 to 9e9d834, applied to [stock bd5911a](https://github.com/jrouwe/JoltPhysics/commit/bd5911a095b58335f9774da7184e71af47b2545d). Credit to clime-alertviz. |
| [02 · Contacts, distance and casts](patches/02-contact-and-cast-fixes.patch) | Apply after 01. Includes the capsule regression, new checks for older stock issues and tests where two objects compete for the same cast. |
| [03 · Optional rays](patches/03-optional-rays.patch) | Apply after 02 to include ray/sphere and ray/cylinder tangency, root precision and related swept sphere checks. |

**For the capsule fix**, start at `bd5911a` and apply 01 then 02, or use `core` mode below. The [test alone](history/capsule-test-only.patch) applies directly to the reviewed PR revision `9e9d834`. Patch 02 includes that test and needs the newer base. It does not apply cleanly to `9e9d834`. Patches 01–03 leave the contact solver and determinism hashes unchanged.

## Optional contact solver

The [separate solver series](solver/) addresses sliding bodies that stop, spin or jump at an edge or tile joint. On [12,856 paths clear of a rounded edge](solver/RESULTS.md), velocity changes above 0.0001 m/s fell from 9,200 to zero. Stock and both solver builds still missed the same 24 fast crossings. See the [sweeps](solver/#large-sweeps), [remaining issues](solver/#what-still-fails) and [replay instructions](solver/REPLAY.md).

**[Patch 69](solver/#what-patch-69-costs) is off by default.** It kept the lower support in all 192 trials where a listener disabled the upper one, up from 0. With a passive listener, eight active plates over 25 tiles each took a median 2.38 µs per update without 69 and 49.69 µs with it on an Apple M5. These times cover all eight plates together.

## What changed

- **Penetration.** A zero-area neighbour can cause expansion to stop on an interior face. The repair handles degenerate support geometry and retries a failed expansion from a different starting simplex when warranted. It keeps the original sphere tests.
- **Distance.** When float progress stalls, use a bounded higher-precision search and support bounds to resolve ambiguous cutoffs. Retain the original contact path for possible overlaps.
- **Motion.** A glancing approach can be filtered out if its contact normal tilts the wrong way. Moving sharp shapes and initial overlaps need different checks. A sphere already touching a triangle can also lose the hit to a single rounding step.
- **Which object wins.** Even a correct normal can come with the wrong contact points. The [three two-target checks](sharp/README.md) compare the collector in both orders. Use the stored hull boundary for the rim and inspect incident faces at the extreme vertex to locate the contact.

## Measurements and remaining limits

| Test | Before | Repaired |
| --- | ---: | ---: |
| [Capsule against box](coverage/limits/README.md), 1,734 queries | 1 stock miss, 27 with the proposal | 0 misses |
| [Six faces](coverage/README.md), 1,728 casts | 180 approaches missed, 252 departures accepted | 0 / 0 |
| [Point and box](coverage/README.md), 3,949,440 poses | 1,145,460 false zero distances | 0 |
| [Lens against floor](sharp/README.md), 10 queries | 8 wrong targets | 0 |
| [Tangency](coverage/README.md), 32,256 rays per function | 6,286 hit decisions wrong per function | 0 with optional rays |

**Closest-point accuracy still has a limit.** On that grid, the number of points outside tolerance fell from 262,157 on stock to 1,690 after the repair. The worst point error on a positive distance fell from 2.82843 m to 0.6251 mm. [Matching all 3,949,440 poses](coverage/results/paired.tsv) showed that 1,390 of those errors were identical on stock. For the other 300, stock had reported zero distance across a real gap, so there was no positive-distance point to compare. **No previously passing point became a failure on this grid.** See the [thresholds and paired replay](coverage/README.md).

[Other scale tests](coverage/limits/README.md) still find conservative zero answers on kilometre-scale shapes. [Wide faces and high-valence vertices](sharp/README.md) can take extra time and memory. A query fix can also change downstream motion. The [solver tests](solver/) cover sliding across compound tiles separately. No general performance or platform-wide correctness claim is implied.

## Reproduce the build

Use a local checkout containing the pinned commit. The helper exports fresh source directories. Your checkout stays untouched. Run from this folder on Apple Silicon with CMake, Ninja, Apple Clang and Python 3.12. Use trusted builds because the probes reuse the compiler commands recorded by CMake.

```bash
set -eu
: "${JOLT:?Set JOLT to the path of your local JoltPhysics repository}"
shasum -a 256 -c SHA256SUMS
work=$(mktemp -d)
bash prepare.sh "$JOLT" "$work/src" full
bash build-mac.sh "$work/src" "$work/full-release" release
REPAIRED="$work/full-release"
python3.12 -B history/probe.py "$REPAIRED"
python3.12 -B coverage/run.py "$work/queries" "$REPAIRED"
python3.12 -B sharp/check.py "$REPAIRED" "$work/combined"
python3.12 -B matrix/replay-mac.py "$REPAIRED" "$work/matrix"
```

The preparation modes are stock, proposal (01), core (01 and 02) and full (all three). Use a new source and build directory for each. To run the double-precision assertion suite, use double as the last argument to build-mac.sh. The standalone probes above use single-precision Release builds.

On Apple M5 with Apple Clang 21, the clean builds passed [820 core tests](results/core-release.txt), [828 including rays](results/full-release.txt) and [836 with deterministic double precision and assertions](results/full-double.txt). The [interaction matrix](results/matrix.txt) flagged zero of 13,475,016 calls against its own reference checks. These counts cover different test sets. The grid and extreme-scale probes above are separate. Other platforms remain unverified.

[Jolt's MIT licence](LICENSE) applies to the included Jolt material.

Assisted by Codex
