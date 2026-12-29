# Nearby poses and unusually long shapes

Stock is the [pinned revision](https://github.com/jrouwe/JoltPhysics/commit/bd5911a095b58335f9774da7184e71af47b2545d). Proposal is the source delta from #2308 on that pin. Full adds the repairs and optional rays. All columns use the same generated inputs for each row.

| Probe | Stock | Proposal | Full |
| --- | ---: | ---: | ---: |
| Capsule edge, missed contacts / 1,734 | [1](r8stock-release/capsule.txt) | [27](r8proposal-release/capsule.txt) | [0](full-release/capsule.txt) |
| Rotated edge, missed contacts / 20,808 | 4 | 4 | 0 |
| Rotated edge, reported depth off by more than 1 mm | 39 | 0 | 0 |
| Sphere endpoints, mirrored scales and stored-hit errors / 24,316 | [0](r8stock-release/endpoints.txt) | [0](r8proposal-release/endpoints.txt) | [0](full-release/endpoints.txt) |

[capedge.cpp](capedge.cpp) moves the box in small float increments near the capsule and tests both orders at multiple separation limits. The [endpoint checks](sweep_exact.cpp) use exactly representable starts and ends. They are controls for accidentally changing a hit at the boundary.

## Cases that still need care

The [small-box test](zerogap.cpp) at a 4 km half-length has 1,908 judged gaps. [Stock](r8stock-release/gaps.txt) calls 1,348 of them touching, the largest 1.99 m. The [combined repair](full-release/gaps.txt) still calls 205 touching, the largest 3.07 mm. Among nonzero results, two stock distances exceeded 1 mm error, worst 40.3 mm. The repair has three, worst 2.59 mm. The nonzero subsets differ. These inputs use a separate alternating-projection reference from the exact axis-aligned [point grid](../README.md). Counts from the two tests cannot be combined.

[Near the cutoff](cutoff.cpp) the reference probes separations within three float steps of the boundary, then repeats over a wider band. The classification itself can be ambiguous there. In the first 9,450-query extreme-scale set, [stock](r8stock-release/scale.txt) returned 5,665 hits, with 1,603 depth errors over 0.1% of the smaller size. The [repair](full-release/scale.txt) returned 5,486 hits, seven above that threshold and none over 1%. See the [other boundary set](full-release/boundary.txt) for comparison.

Run from this folder with absolute paths to trusted local single-precision Release builds on Apple Silicon. All probes print measurements. Inspect the counters even when the runner exits successfully.

```bash
set -eu
work=$(mktemp -d)
bash check.sh "$STOCK" "$work/stock"
bash check.sh "$PROPOSAL" "$work/proposal"
bash check.sh "$REPAIRED" "$work/repaired"
```
