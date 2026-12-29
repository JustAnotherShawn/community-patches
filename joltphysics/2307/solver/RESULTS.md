# Contact solver results and known limits

[Solver patches and test results](README.md) · [Replay instructions](REPLAY.md) · [Original collision fix](../)

## Contact handling

This optional solver series addresses speculative contacts that stop, launch or turn a sliding body. It preserves separated witnesses on eligible isolated contacts, uses the shared span of parallel edges without shortening the measured gap, and checks whether adjacent box tops cover the part of a joint the body crosses. A real rise or exposed edge retains its contact. One scale wrapper around a static compound is supported for a box or convex hull mover. No global tolerances change.

In a [one-tick rounded-edge test](evidence/ledges.tsv), 12,856 paths had more than 1 mm of clearance. Stock Jolt at `bd5911a0` changed velocity by more than 0.0001 m/s relative to free motion on 9,200 of them. [Without 69](evidence/ledges-no69.tsv) and [with 69](evidence/ledges-final.tsv), zero paths exceeded that threshold. The tilted-edge control also had no false responses on 3,168 clear paths and no misses on 3,168 crossings. These counts describe the tested geometry and settings.

## Optional listener fallback and its cost

A plate constrained to translation along gravity may span two supports of different heights. If a contact listener disables the upper support, the plate can fall through the lower one. [Patch 69](optional/69-disabled-plate-support.patch) retries the next distinct support. It fixed all 192 tested combinations of tile order, scale, cache, warm starting and listener behavior. The worst measured sink without it was 211.55 mm after 12 ticks. Both configurations passed the 10,464 capacity and restitution trials.

Patch 69 is **off by default**. With reduction and a listener enabled, qualifying plate pairs repeat narrow-phase work even when the listener only observes. On an Apple M5, a single worker updating eight active plates over 25 tiles each took a median **2.38 µs per update with 69 off and 49.69 µs with it on**. At three tiles per plate the medians were 2.42 and 11.01 µs. With no listener the 25-tile medians were 2.24 and 2.15 µs. These [measurements](evidence/plate-time.tsv) cover all eight plates together in a deliberately demanding case. A cheaper implementation should still handle a listener changing settings on an already cached contact.

## Known limits in stock Jolt

- Fast bodies can miss a rounded edge with discrete collision detection. We got no contact on [24 of 6,648 true crossings](evidence/misses.tsv). Stock `bd5911a0` missed the same 24 inputs. Initial gaps were 20.93–23.49 mm, outside the default 20 mm `mSpeculativeContactDistance`. The body moved about 35 mm in one step and ended as much as 2.4 mm inside the edge. The multi-step test reached 4.34 mm of overlap. With the solver patches, a 25 mm speculative distance or LinearCast with `mLinearCastThreshold = 0.01` and `mLinearCastMaxPenetration = 0.0001` eliminated those misses in this test. These are controls. Defaults remain unchanged.
- Sharp bodies can settle a few tenths of a millimetre inside the floor after a step down. This occurs in stock too. The penetration is below Jolt's 20 mm `mPenetrationSlop`, so position correction leaves it in place.

## Remaining tradeoffs

On the [original 51,744-case stress screen](evidence/screen-0.tsv) the series cleared 34,677 stock flags and added six. Three sharp descents ended 0.439, 0.312 and 0.318 mm low, crossing the screening threshold. Three narrow-tile cases with true 0.05 mm rises hopped 1.009, 8.014 and 3.887 mm. The latter are a cost of keeping levels distinct. The comparison also found 38 new timeouts and 42 new peaks over 20 mm relative to stock, including already flagged cases. Screening flags can overlap and do not establish physical correctness.

The current support and forward tile must belong to the same body pair for the local joint check. Separate static bodies can still kick. A merged contact can represent coplanar tiles with different materials by a single child ID. This makes some listener settings depend on insertion order. Slow stalls and long-tile excursions also remain. The optional listener fallback only handles distinct supports.

Native tests ran on Apple Silicon. Emulated Linux x86-64 interpreter checks passed. The emulator's JIT produced inconsistent results. Windows x86-64 compilation covered the two modified source files only. Native Intel, Linux and Windows runs are still needed.
