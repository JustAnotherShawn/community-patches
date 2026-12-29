# Distance, glancing casts and rays

The first [point and box check](repro.cpp) puts a point beside a box with a 1,000 m half-length. Projecting onto the near face gives a gap of 0.666600 m. Stock [returns 0.878044 m](results/stock/repro.txt), even when the caller caps the search at the exact squared gap. The [repaired query](results/repaired/repro.txt) returns 0.666600 m with and without the cap. The test also checks the direction and both closest points.

## Measured differences

On this Apple Silicon Release run, the six [stock](results/stock/) and [proposal](results/proposal/) outputs matched byte for byte. The proposal column represents the reviewed source changes ported to the same stock commit. The [repaired run](results/repaired/) uses all three patches, including the optional ray changes.

| Check | Inputs | Stock or proposal | Repaired |
| --- | ---: | ---: | ---: |
| [Glancing approaches](rim.cpp), default misses | 10,745 | 3,293 | 0 |
| [Six faces](rim_axes.cpp), missed approaches / accepted departures | 1,728 casts | 180 / 252 | 0 / 0 |
| [Point and box](grid.cpp), positive gaps returned as zero | 3,949,440 poses | 1,145,460 | 0 |
| Same grid, finite result above exact cap | 3,949,440 queries | 262,249 | 0 |
| Same grid, closest point outside tolerance on a positive result | 3,949,440 poses | 262,157 | 1,690 |
| [Rotated boxes](holdout.cpp), outside points reported inside | 240,000 outside queries | 148,535 | 0 |
| [Sphere and cylinder](tangent.cpp), wrong hit decision per function | 32,256 rays each | 6,286 each | 0 each |
| Same rays, wrong number of sphere roots | 32,256 queries | 9,918 | 0 |

Counts overlap. The six-face probe includes both directions, two-sided queries and mirrored scales. On stock the two-sided calls all found a hit. A slight tilt can reverse the sign of the approach test near a rim. The rotated probe uses 150,000 poses in both orders, with two extra cutoffs for every outside point. The ray probe uses an integer right triangle to put the closest point exactly halfway along each direction vector. Changing the radius by one grid unit (1/16,384 m) either side of tangency gives zero, one or two roots by construction.

## Remaining closest-point error and the stock comparison

**1,690 of the 3,949,440 repaired queries still return a point outside our tolerance.** Stock had 262,157 such flags and also reported zero distance for 1,145,460 positive gaps. A zero skips the point check. Counting the flags alone hides that difference.

We [matched every input in loop order](results/paired.tsv). For **1,390** of those 1,690 cases, stock's measured point error was exactly the same. On the other **300**, stock returned zero for a positive gap. The repair recovers a positive distance but its point remains outside tolerance. **No point that passed on stock crossed the failure threshold.** These statements apply to this grid. They do not establish that every returned coordinate improved.

| Box half-length | Stock point flags | Repaired point flags | Same measured error on stock | Stock returned zero for the gap | Previously passed |
| --- | ---: | ---: | ---: | ---: | ---: |
| 100 m | 8,180 | 900 | 750 | 150 | 0 |
| 200 m | 13,714 | 790 | 640 | 150 | 0 |

These are the only two half-lengths with remaining point flags. The [grid](grid.cpp) compares the returned box point with the perpendicular projection. Its tolerance is the greater of 0.1 mm and two millionths of half-length. The worst point error on a positive result fell from 2.82843 m to **0.6251 mm** across the full grid. The largest remaining scalar distance error was 0.01565 mm. A point can move sideways even when the distance is accurate.

To repeat the [pose-by-pose comparison](pair.py), run the command below in this folder. It checks each instrumented run against the saved aggregate output before matching errors. Different compilers or platforms may give different results.

```bash
python3.12 -B pair.py "$STOCK" "$REPAIRED" > paired.tsv
diff -u results/paired.tsv paired.tsv
```

## Replay

Run here with Python 3.12 and trusted local Apple Silicon CMake/Ninja Release builds. Each must contain a compilation database with the Jolt unit tests enabled and a matching libJolt.a. Use distinct build directory names. The runner creates fresh output folders.

```bash
set -eu
work=$(mktemp -d)
python3.12 -B run.py --control "$work/controls" "$STOCK" "$PROPOSAL"
python3.12 -B run.py "$work/check" "$REPAIRED"
diff -ru results/repaired "$work/check/$(basename "$REPAIRED")"
```

The control option allows the focused repro, six-face and tangent checks to exit with status 1 on expected failures. The other three probes print counters. Compare those files as well. Exact text comparisons include small float differences that can vary by compiler or platform. A build omitting the optional ray patch will still exercise the unchanged ray routines.
