# Optional contact solver for Jolt Physics

A sliding body can catch on a level joint or turn in midair as it passes a rounded edge. This series changes how Jolt selects and solves those contacts. The [box–sphere and capsule fixes for #2307](../) work independently.

Start with the [results and known limits](RESULTS.md) or [replay both configurations](REPLAY.md). Apply the [solver patches](patches/) in order after 01–03 on `bd5911a`. The numbering starts at 56 and skips 57 and 58. [Patch 69](optional/69-disabled-plate-support.patch) is an **opt-in** listener fallback. It fixed all 192 disabled-support cases. The [timings below](#what-patch-69-costs) show the cost even for a listener that just counts contacts.

## Reading the results

| Evidence label | Build |
| --- | --- |
| `stock`, `public` | Jolt `bd5911a0` alone, then patches 01–03 |
| `s64`, `s65`, `s66` | 01–03 plus solver through the named patch |
| `no69` | **Default solver build.** Through 66 plus 67, 68, 70 and 71 |
| `final` | Same with [69](optional/69-disabled-plate-support.patch) enabled. The name identifies a test build |
| `alone`, `final-alone` | Stock plus solver through 66 or 71 with 69, respectively, without 01–03 |

## What patch 69 costs

A plate that can only move vertically rests on two tiles. A is 1 mm below B. The solver keeps B to conserve contact slots. When a listener turns B into a sensor or sets its inverse mass scale to zero, A has already been discarded. With the standard reduction the plate could sink **211.55 mm into A in 12 ticks**. All 32 unscaled cases passed through 59, then none through 64–66. Stock also failed all 32 exact-height checks, with results depending on tile order.

[Patch 69](optional/69-disabled-plate-support.patch) tries the next distinct support when the listener leaves no physical constraint. It checks the geometry again each tick on qualifying plate pairs with a listener, preserving the manifold cache for warm starts. This also covers changes made from OnContactPersisted. Retaining the old pair-cache lookup in a [control](evidence/listeners/ablation.tsv) left the plate 1.725 mm inside A before the next tick. With 69, **32/32 unscaled and 160/160 scaled trials passed**, versus 0/192 without it. Both builds passed all [10,464 capacity and restitution controls](evidence/plates-final.txt).

Median microseconds per 60 Hz update for eight active plates, one worker, seven timed runs of 800 updates after 120 warm-up ticks. An observer counts contacts without changing them. [All samples](evidence/plate-time.tsv)

| Tiles under each plate | 69 off, observer | 69 on, observer | 69 off, no listener | 69 on, no listener |
| ---: | ---: | ---: | ---: | ---: |
| 3 | 2.42 | 11.01 | 2.23 | 2.18 |
| 11 | 2.37 | 25.58 | 2.17 | 2.18 |
| 25 | 2.38 | 49.69 | 2.24 | 2.15 |

The 25-tile observer case costs an extra **47.31 µs per update** for all eight plates combined. It goes from zero to eight validations per tick. This deliberately exercises the expensive path. In the separate [resting grid](evidence/grid-time.tsv), the 1 mm span took 160.9 µs on 66 and 163.3 µs with all five patches. At 19 mm it took 178.5 and 179.0 µs. An optimization would need to preserve the persisted-listener and eight-slot controls.

## What changed

- **[65](patches/65-parallel-edge-contact.patch) and [67](patches/67-tilted-edge-gap.patch)**. On the symmetric gravity-on hit, false turns over 0.01 rad/s fell from [163/192 through 64](evidence/spin-s64.txt) to [54/192 through 66](evidence/spin-s66.txt). Worst turn fell from 5.072 to 0.267 rad/s. Extending a tilted rounded edge all the way to the unrounded face sometimes placed an endpoint closer than the original witnesses. A 2 mm gap became 0.555 mm during 1 mm of travel. Patch 67 keeps the original pair at that endpoint. False impulses fell from 64 to zero on 3,168 clear paths. All 3,168 crossing controls still got an impulse. See [edge checks](evidence/edges/summary.tsv), where `guard` means 66 with 67 alone.
- **[66](patches/66-joints-in-any-tile-pattern.patch) and [70](patches/70-projected-joint-tolerances.patch)**. Patch 66 clears 216/320 kicks in each of six additional level layouts, including a grid, bricks and a turned floor 200 m out. It can also treat a real 0.01 mm rise or 0.25 mm gap as closed when only the perpendicular tile width grows. With gravity along Y, a large Z coordinate need not degrade Y precision. Patch 70 projects rounding allowances onto the measured directions and requires a covering interval. Across [26,880 comparisons](evidence/width.tsv) with the 1 m half-width control, 5,616 velocity differences over 0.001 m/s on 66 fell to zero with 01–03 and the full solver. The largest remaining difference was 0.00000334 m/s. An earlier trial also tightened the moving base check, adding [six flags and 13 timeouts](evidence/trial-changes.tsv). That version was discarded.
- **[68](patches/68-scaled-compound.patch)**. A single scale wrapper around a static compound now participates in the same support tests for a nonsensor box or hull. Of 5,120 level starts across eight scaled layouts, [4,760 flagged on 66 and none with 68](evidence/layouts/level.tsv). In 44,800 power-of-two scaled rows, printed outputs matched equivalent unwrapped controls exactly. In 6,400 other rows the maximum component differences were 0.000039 m/s and 0.000258 rad/s. [Step and gap responses](evidence/layouts/scaled.tsv) change relative to 66. Agreement with the corresponding baked geometry does not establish that every rise is physical.
- **[71](patches/71-retry-box-edge.patch)**. On an oblique pass, a small component along a long box edge can select the far endpoint and fail the witness check in 62. For two boxes the solver retries a direction perpendicular to the edge, with both original support and clearance checks. Of 16,896 trials, an independent separating axis certified 7,920 paths clear by more than 0.1 mm. The 294 false impulses with 1 mm radii disappeared. Only those 294 rows changed versus 66 plus 67. The remaining 8,976 trials have no independent hit verdict.

## Large sweeps

Each block has 22 groups, ten layouts, 240 generated starts per layout and an energy filter. Flags combine speed, height, penetration, arrival and endpoint checks. They are screening thresholds. Timeouts and peaks can already belong to flagged inputs, so their identities were compared separately.

| Seed offset | Judged | Flags 64 → 66 | Timeouts 64 → 66 | Peaks over 20 mm 64 → 66 |
| ---: | ---: | ---: | ---: | ---: |
| [Original](evidence/screen-0.tsv) | 51,744 | 16,866 → 16,834 | 5,251 → 5,237 | 3,909 → 3,882 |
| [2,000](evidence/screen-2000.tsv) | 51,744 | 16,712 → 16,689 | 5,167 → 5,147 | 3,910 → 3,890 |
| [4,000](evidence/screen-4000.tsv) | 51,744 | 16,844 → 16,811 | 5,215 → 5,201 | 3,873 → 3,844 |

Across **155,232 trajectories per build**, 66 cleared 88 flags, 48 timeouts and 76 peaks, with zero new cases in those comparisons against 64. Both through-71 builds reproduced the through-66 group logs byte for byte, including flagged inputs and summaries. The probe does not print individual clean trajectories. The original block also matched byte for byte between 64 and 65.

On the original 51,744, stock had 51,505 flags. Through 66, 34,677 cleared and six were new. There were also 38 new timeouts and 42 new peaks relative to stock. Versus 01–03 alone, nine flags, 28 timeouts and 44 peaks were new. All [new thresholds](evidence/new-0.tsv) were already present through 59. See the [six cases and stock limits](RESULTS.md).

## What still fails

1. **Separate bodies.** Three separate static tiles still kick 240/320 boxes, including 180/240 with a lower rear tile. Separating only the rear tile gives zero kicks. A distinct front body leaves the current support outside that body pair. On [120 of 320 starts](evidence/layouts/comparison.tsv), 65 raises vertical speed by more than 0.01 m/s while reducing spin. In [one example](evidence/layouts/separate-example.tsv) the upward velocity rises from 1.893 to 3.889 m/s, while spin falls from 12.546 to 0.081 rad/s. The number flagged stays the same.
2. **Mixed materials.** All 192 comparisons between a friction combine function and equivalent listener settings agreed. Merged coplanar tiles can share one child ID. On a 5 m/s seam, reversing tile order changed final speed from 4.101 to 4.591 m/s. Making one child a sensor could also suppress its solid neighbor, allowing up to 28.25 mm of sink. Patch 69 only recovers already distinct supports. Disabling reduction exposes separate IDs and bypasses the reduced seam fix. [Callback and velocity evidence](evidence/listeners/summary.tsv)
3. **Slow motion and warm starts.** All 72 ordinary unscaled crossings at 0.45, 2 and 5 m/s passed. At 0.03 m/s, 12/24 ended below 0.001 m/s, also seen with warm starts off. On [five scales](evidence/listeners/scaled.tsv) the corresponding counts were 360/360 ordinary passes and 72/120 slow stalls. With 66 and both candidates all 24 unscaled reversal cases removed the rim. The 96 matched warm/cold pairs without a temporary sensor override differed by at most 0.00000048 m/s. In 12 further pairs, disabling all contacts for two ticks let the body fall. Differences reached 0.01236 m/s and 1.0643 mm. These [traces](evidence/listeners/traces.tsv) do not prove a stale impulse. True sensors and listener-wide sensor settings produced zero solved impulses.
4. **Long tiles.** A separate 360-tick check used 1,000 sliding bodies per seed, with seeds 1, 709 and 912. We did not have the prior short run's exact command. On seed 1, hull 3496 went from 57.98 to 109.31 mm peak deviation on 64 → 66. On seed 709, box 2826 changed from a 169.56 mm sink to a 76.52 mm rise. The probe records the signed excursion with greatest magnitude. Neither case was clean before. [Per-input changes](evidence/tiles-delta.tsv) show no additional changes through the all-in build.
5. **Stock-only route.** The first width unit assumed identical outgoing velocities. That assumption failed on [stock plus the solver](evidence/builds/width-velocity-initial.txt). The revised unit test checks the actual front contact on a rise or gap and uninterrupted motion on a closed joint. The wider velocity check remains separate. Stock alone differed from its narrow control in 10,736 trials, stock plus 66 in 11,324 and stock plus all follow-ups in 9,960. The collision fixes in 01–03 matter here. A retained contact can still kick too hard on a real step.

## Regression and platform checks

[Unit results](evidence/builds/summary.tsv) on macOS arm64 with Apple Clang, including all [seven new red/green checks](evidence/red.tsv).

| Stack | Release | Deterministic single | Deterministic double with asserts | ASAN with asserts |
| --- | ---: | ---: | ---: | ---: |
| Through 66 | 846 | 846 | 854 | 846 |
| Through 71, 69 off | 850 | 850 | 858 | 850 |
| Through 71, 69 on | 851 | 851 | 859 | 851 |

For the original 69-off measurements we reused matching objects and rebuilt the two changed translation units. Stock plus solver alone passed 761 through 66 and 766 with all follow-ups. The [ten fixed fixtures](evidence/history-final.txt) passed in all five Release configurations. The [12 scene hashes](evidence/scenes-final.tsv) agreed for one and ten workers on 66 and with all follow-ups, matching 64. The same three builds also agreed across the [360 crowd rows](evidence/final-grid.tsv). The locked [1,920 level starts](evidence/split-final.tsv) had zero flags with 66 and all follow-ups.

The [rotated LinearCast check](evidence/ccd/isolated-63-rotations.tsv) isolated 63 by reversing it on 66. It removed all 1,728 level false responses and changed none of the other 15,552 rows. Of 3,072 phase rows, the [isolated comparison](evidence/ccd/isolated-63-pairs.tsv) changed only 243 level cast rows. All discrete rows were identical. The [broader comparison from 59](evidence/ccd/s59-to-s66-pairs.tsv) also changes six discrete level rows. Neither comparison changed a nonlevel row. The tight setting here uses threshold 0.1 and maximum penetration 0.0001 m.

Linux x86-64 SSE2 ran under Blink on Apple Silicon. The interpreter passed [18 solver tests through 66](evidence/linux-s66.txt) and [23 with all follow-ups](evidence/linux-final.txt) on five consecutive paired reruns. Blink's JIT produced [environment-dependent failures](evidence/linux-env.tsv) on both builds, including [a scaled-floor failure](evidence/builds/linux-jit-example.txt). The cause is unresolved. Windows x86-64 cross-compilation of the [two touched source files](evidence/builds/windows-final.txt) succeeded. Native Intel, native Linux and Windows execution remain unverified.

Jolt is distributed under its [MIT license](../LICENSE).

Assisted by Codex
