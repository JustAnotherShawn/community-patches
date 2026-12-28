# DataFusion window functions and frames

[Summary](../) · [Findings by operator](../FINDINGS.md) · [Short controls](../examples/) · [Apply in order](#patch-order)

Mac review, 28 December 2026. Base commit `85e8473299397884bec463222a8f6e30d8e7480b`. The full applied tree is `cfc1a92de5ada78ef6d59c5baaba48a71726218f`.

Apply all 51 entries for the tested candidate. Entry 38 includes the smaller version of 26 and patch 27. Entry 41 includes patch 30. Both intermediate trees match their 44-file manifests. Subsequent changes after entry 38 affect only the optimizer's type coercion source, including its unit tests. Its Cargo manifest matches stock at these stages. The aggregate crate uses num-bigint for temporary calculations.

The JSON files retain the original run labels and hashes. `stock` is the pinned upstream version, `four-v2` is an early combined prototype and `h9x` is the final candidate. Other short labels refer to intermediate experiments. The paths associated with raw log hashes identify runs and are not dependencies. This packet includes the summaries and replay sources, omitting machine logs, caches, binaries and scratch builds.

## Local verification

The full tree passed **11,423 Rust tests and all 332 SQL files**. Nine tests were ignored. Seven filtered dynamic FFI checks passed separately. Formatting passed. Separately, 16 window SQL files passed with one test thread. Repeated probes are excluded from the Rust count.

The optimized tools repeated all 160 typed-offset checks, the large-date and nested partition controls and 44,520 streaming checks. The numerical sweep matched 3,327,480 reference answers across six families. The nested-key sweep matched 408,576 cells across 672 queries and the interaction matrix matched 28,288 cells. The observer harness matched all 57 on/off comparisons and all 28 forced-spill checks with 200,000 rows each. Its 399 state dumps were unchanged from an earlier control with six follow-up fixes. Ten first-merge results changed to match the finite-state expectations.

## Performance

These are medians in milliseconds from eight measurements per variant and input on this Mac. The query computes nine sliding statistics over 20,000 rows with a 512-row frame. Use the raw timings for dispersion. This is an accuracy trade-off, and the cost relative to stock is material.

| Input | Stock | four-v2 | Current |
| --- | ---: | ---: | ---: |
| cents | 23.571 | 40.065 | 39.851 |
| offset1b | 24.964 | 48.050 | 48.631 |

For the same 23-hour frame over 200,000 hourly rows, an earlier prototype used 47.047 MiB peak process RSS with the wide interval. The current build used 42.000 MiB with that encoding and 41.859 MiB with the short one. Each value is the median of three runs and includes input registration. The direct pruning check retained 50 rows in all 16 variants. The six-sample monthly wall time was 229.921 ms versus 230.724 ms on the earlier 752d07c9 tree. Other local activity can influence wall time.

## What this costs on 100,000 rows

The same 100,000 rows were used for timing and result checks. The first value is 1e20. The remaining x values vary by about ±100 around one billion. That large first row deliberately stresses retraction. This is a single-partition local workload and does not predict latency on a production system.

| Query | Frame rows | Stock ms | Candidate ms | Difference ms |
| --- | ---: | ---: | ---: | ---: |
| VAR_POP | 512 | 9.91 | 12.55 | +2.64 |
| SUM and AVG | 512 | 23.07 | 26.62 | +3.55 |
| All nine | 512 | 119.98 | 239.74 | +119.75 |
| VAR_POP | 8,192 | 10.02 | 12.51 | +2.49 |
| SUM and AVG | 8,192 | 22.43 | 25.99 | +3.56 |
| All nine | 8,192 | 118.35 | 328.95 | +210.60 |

Each entry is the median of six runs, with build order reversed halfway through. The timer starts after data registration. It includes SQL planning, execution, sorting and collection. The driver warms up the query once per process. The 512-row frame includes the current row.

On the first row after the outlier expired in the 512-row variance query, the expected answer was 3325.409201. The candidate returned 3325.409201. Stock returned 4.722366482869645e+21. Stock exceeded one part per million on 99,488 of 99,488 subsequent frames including that first one.

The independent check stores each input exactly as an integer scaled by 2²³. It uses exact integer sums and squares, then rounds the final division. It checked VAR_POP alone, SUM and AVG as a pair, and those same three columns in the nine-statistic result. Across 1,200,000 outputs, 1,200,000 matched the exact reference after rounding. Every result was within one floating-point step. The other six columns in the timed workload are excluded from this count.

The files `workload.py`, `workload.json` and `bench.sql` contain the data generator, measurements and query definitions. Use two release builds of `probes/runner`, one against the stated stock commit and one against the full series. Pass the stock qc path, candidate qc path and a new result directory to workload.py.

A second check reads the original binary inputs and the saved nine-column outputs. It represents both inputs as integers scaled by 2⁴⁰. It derives the six remaining statistics from integer cross-products and uses integer midpoint comparisons for rounding square roots. Both widths together yielded 1,199,992 matching numeric values and eight expected NULLs on those six columns. Across all nine statistics, all 1,800,000 positions matched, including those eight NULLs. This total overlaps the three-column check above.

For each of the six additional columns, stock exceeded one part per million on every frame after the outlier expired, at both widths. This is deliberately severe input. It says nothing about how often a production dataset would hit that error.

Use the [runner build instructions](../examples/#prepare-the-runners) for both checkouts. They select `probes/stock.Cargo.lock` for the stock runner and the bundled runner lock for the candidate. From this packet, with both scratch paths set, run the following.

```bash
python3.12 -B workload.py "$stock/target/release/qc" "$candidate/target/release/qc" new-results
python3.12 -B check-six.py new-results > new-six.json
diff -u six.json new-six.json
```

The secondary check validates the recorded file hashes before reading values. Compare the candidate counts first if a different toolchain changes stock rounding. Timings will vary.

## What to review first

The four reports require two independent checks. First establish which rows belong in the frame. Then calculate the result over those rows. We used distinct powers of two for membership tests so that swapping one row for another would change the answer even if the count stayed the same.

| Report | What can go wrong | What the checks look for |
| --- | --- | --- |
| #28099 | Retracting a large value can leave its numerical error behind. | The population variance of 1 through 5 returns to 2 once the outlier expires. The standard deviation of two equal values is zero. |
| #26222 | A departed infinity or NaN can poison later finite frames. | The counts of exceptional values fall as they expire. The next finite sum and average must recover. |
| #28063 | Dictionary offsets can select a different range from their underlying values. | Compare the same ordered data in plain and dictionary form. Frame search, streaming completion and pruning need to agree. |
| #26689 | Different physical representations of a nested NULL can split peers or partitions. | Repeat with different batch boundaries, nested dictionaries and additional window functions. |

## Calendar and precision follow-ups

The table uses the identical SQL, batch sizes and expected rows for each build. The 770 comparisons include two short compatibility examples plus 384 boundary tests and 384 controls. Stream registrations are excluded. The 96 comparisons exercise COUNT, SUM and FIRST_VALUE with duplicate values and NULLs.

| Case | Stock | Earlier combined build 7e4d87cb | Current build cfc1a92d |
| --- | --- | --- | --- |
| Melbourne calendar components plus extreme elapsed nanoseconds | 290 right, 480 wrong | 384 right, 386 rejected | 770 right |
| Same-side fractional frames and exact controls | 24 right, 72 wrong | 24 right, 72 rejected | 96 right |

The original fractional probe used unquoted negative numeric literals in eight queries. Both parsers rejected the syntax. The table uses quoted decimal strings for those cases and a fresh stock run. Fractional text on an INT key is a different issue. Both stock and this build can reject that conversion. Decimal keys with zero fractional digits are included in the analyzer checks.

- A large calendar step must move the local date even when the result lies outside the calendar library’s range. The offset lookup can use the nearest stable date. The target instant itself must stay wide. The Berlin control checks two original queries and cases spanning 675 Gregorian cycles.
- One day in Singapore lasted 22½ hours. In Apia, two nominal dates mapped to one instant. A planner that assumes each day has 24 hours can reject a valid frame before it reaches those rows.
- Check complete interval lengths when a temporal key is available. Comparing the day field first can allow a reversed frame from one day to 48 hours in UTC. A named zone gets its own conservative allowance. The pruning code still uses the 26-hour bound across zones. The largest spread in the pinned table was 25½ hours.
- At the edge of the signed nanosecond field, rounding one more tick can overflow. An elapsed duration can keep the timestamp resolution. With calendar components the calculation keeps the civil date step and rounds the remaining offset in wider arithmetic. The same direction is used in the stream completion and pruning checks.
- A frame can fall between two representable keys. Rounding its ends toward its interior can make the written bounds appear reversed. Re-express the near bound on the other side with the opposite sign, preserving NULL peers and any real members at clock changes. Where a common calendar shift cannot be negated, a strictly crossed gap with identical civil components can be expressed as an empty interval for finite keys.

## Patches 21 and 22 and subsequent checks

The first 33 entries include patches 21 and 22. The final tree changes 44 files from stock. The table compares the same SQL and expected answers on each relevant build.

| Test | What failed before | Verified result per build profile |
| --- | --- | --- |
| 448 exact checks of equivalent spellings, including NULLs, duplicate keys and clock changes | Stock missed 356 row sets and rejected 16 cases. After patch 22, the 32 errors all involved the minimum day. | 448 matched |
| Typed minimums | Negation rejected both valid minimum-day encodings. A deliberately incompatible duration panicked in the debug analyzer. | Four valid cases passed and two incompatible calls returned errors |
| 16 typed decimal checks | Patch 22 accepted four reversed pairs with different scales. | 16 matched |
| 120 checks of temporal ordering | Stock admitted 38 reversed pairs and refused 22 that the calendar envelope allows. Before patch 25, 40 reversed pairs still passed. | 76 allowed and 44 reversed pairs rejected |
| 400 decimal exponent checks | Patch 22 admitted 148 reversed pairs. Rejecting every unknown comparison instead refused 188 valid ones. | 232 valid matched, 20 reversed refused, 148 reversed gave empty finite frames and kept NULL peers |
| Float offsets at decimal boundaries | Of 96 cases through patch 27, 56 had wrong membership, four reversed bounds were accepted and four valid bounds were refused. | 96 matched |
| Equivalent minimum days, including clock changes | 16 of 130 refused through patch 27. | 130 matched |

**Intentional validation difference.** The smaller 26 accepts both orderings when the exponent cannot be read as i64 and both offsets are strictly inside the same decimal gap. The 148 reversed cases were accepted, with zero finite rows and the correct NULL peers. A strict rejection test still flags all 148. The original test is in `probes/strict26.py`. No direct big-integer dependency was added to the optimizer.

**Clock changes.** A civil day and 24 elapsed hours are interchangeable on a fixed clock. Around a Berlin clock change, nominally equivalent versions of the minimum day can span three rows. Patch 29 retains the two original rounded bounds for row-by-row evaluation when negation would overflow and a calendar change may matter.

The separate census checks all 597 zone identifiers against the exact intervals in chrono-tz 0.10.4. Weekly sampling captured every minimum and maximum offset in that version. Recheck this on dependency upgrades. We checked 1,208 planner decisions and independently calculated membership for 134 finite and 134 streaming cases. The allowance describes a possible range of offsets. It does not guarantee that a particular historical transition happened in the required direction. For example Pago Pago repeated a day while Apia skipped one. An allowed frame can still be empty. Keyless validation has less information than schema-aware planning.

## Calculated offsets and strict boundary checks

The original four DataFrame examples use the result of arithmetic as an offset. For example, subtracting 1 from 1.1 produces a value six representable steps above the nearest double to 0.1. A person who intended a tenth on a one-decimal key usually expects this to include the same row as 0.1.

| Endpoint of the series | Calculated examples matched | Exact boundary cases matched | Valid pairs rejected | Reversed pairs admitted |
| --- | ---: | ---: | ---: | ---: |
| Through 27 | 3/4 | 112/144 | unchecked | unchecked |
| Through 29 | 1/4 | 112/144 | unchecked | unchecked |
| Through 30 | 4/4 | 80/144 | 0/16 | 16/16 |
| Through 32 | 4/4 | 144/144 | 16/16 | 16/16 |
| Through 33 | 4/4 | 144/144 | 0/16 | 0/16 |
| Through 37, excluding 34 | 4/4 | 144/144 | 0/16 | 0/16 |
| Review tree, excluding 34 | 4/4 | 144/144 | 0/16 | 0/16 |

Patch 30 restored the four examples. It also rounded the nonzero offset 1.25 to zero on a key spaced 100,000,000 units apart. At the second of two rows, a frame ending 1.25 PRECEDING should include only the first. The two rows carry tags 1 and 2. The result was 3. Offsets of 1 and 2 each produced 1. The same problem affects single precision. Patch 31 guards against that change. Patch 32 fixes an older issue where a half-precision offset was rounded to the nearest step before the two endpoints were considered.

The paired check uses two unequal distances in an open gap, such as 0.20000000298023224 and 0.20000000204890966 on whole decimal keys. One is a widened Float32. Shortening only the first to 0.2 can reverse the order. Patch 33 keeps the original pair if the proposed adjustments strictly reverse it. An ordered narrow interval should exclude all finite keys and include the NULL peers. Reversing the bounds should produce a planning error. Both directions and batch sizes 1 and 32 are tested.

**Interpretation of typed floats.** The conventions in this candidate cannot establish the original intent of a float. Patch 30 rounds to six decimal places of a key step for a double or three for single precision when the input resolution allows. Patch 31 also limits this adjustment to one part in a trillion relative to the double, or one part in a million for single precision. Patch 38 lets a double exactly representable as a single use the latter allowance near a fractional decimal key that cannot itself be represented exactly as a single. The value must be within 0.0005 key steps, with sufficient single-precision resolution. The candidate also requires the nearest single for that decimal key or a distance of less than half a millionth of the key step for cancellation. This check is independent of the opposite endpoint. A nonzero input cannot become zero in this step. Patch 28's shorter spelling within one source step remains the fallback. Intentionally close offsets can still collapse to a tie. Longer accumulated errors can still exceed the tolerance. Half precision uses the actual binary value. For unambiguous decimal boundaries, use typed decimals or exact decimal text.

In the equal-key test, 1,224 returned finite cases matched the strict row rule. A further 324 finite cases returned errors. Another 324 trials with nonfinite or NULL offsets were checked for panics only. Patch 30 alone differed on 146 of the 1,224 under the strict rule, including tiny offsets it intentionally treats as zero. In a separate 9,000-query comparison, every outcome category matched patch 30, including its existing refusals. The generator classified 4,754 as correct results and 2,908 as correct rejections of reversed bounds. The remaining 1,338 include unsupported and out-of-range cases. No wrong rows were reported by that generator.

The raw comparison counts are in `focused.json`. The separate `probes/floats` directory contains the original four-case driver, the extra tests and an output checker. From this packet, run `python3.12 -B probes/floats/check.py "$scratch"` with a fresh writable scratch directory containing your patched checkout as `upstream` and the locked crates cached. The driver copies its runner into scratch. The local verification linked the same Rust sources to the suite libraries and checked the saved outputs. The four-case driver alone prints differences and can exit successfully even when results are wrong.

### Identical decimal and binary values

Patch 33 still had to decide which input was larger when one was text and the other was a float. The exact binary value of 791 + 3/2²⁰ is 791.00000286102294921875. Its shortest round-trip text is 791.000002861023. Comparing those two strings numerically can reject a valid frame. Patch 35 uses enough places for the original binary value in the ordering check. On 64 tests covering both signs, both directions, two representations, tiny values, NULL peers and two batch sizes, the result moved from 48/64 through patch 33 to 64/64.

Patch 36 initially kept the double-precision adjustment limit for two distinct doubles, even when both fit single precision. Patch 37 caps the step used for cleaning up float noise at one unit on coarse keys. A key with scale −8 still has keys 100 million units apart. That spacing should not erase 0.125 from a large offset or prevent a calculated 1.4999999999999987 from being treated as 1.5.

The extended decimal generator used seed 28123519 on two workers. Of 9,000 cases, 4,957 returned the expected rows and 3,162 correctly refused reversed frames. Compared to patch 33 on exactly the same cases, ten additional valid frames ran correctly and three reversed frames were rejected. No returned frame differed from the row oracle. The other 881 cases hit conversion limits. We replayed every one with the detailed error enabled. Arrow reported 194 too large to store, 105 too small to store, 237 overflows and 345 values that did not fit. The generator calls 51 of these valid refusals because it recognizes the upper-bound message and misses the corresponding lower-bound message. They are included in the 105. No success is claimed for those conversions.

Use `python3.12 -B probes/floats/check-mixed.py "$scratch"` to repeat the two extra checks. The logs summarized in `pairs.json` and `conversions.json` use the original supplied generator. The independent 64-case control uses exact binary fractions. Both output checkers were exercised against the local test logs. The bundled Cargo wrappers rebuild in scratch. Locally the drivers used the test suite's libraries directly.

### Rewriting a zero bound

Consider two rows at decimal keys 0.0 and 0.7 with membership tags 1 and 2. At the second row use the distance 0.7 widened from Float32 to Float64 as the start offset in PRECEDING. Through patch 37, ending at CURRENT ROW gave 3, ending at zero FOLLOWING gave 2 and widening the end to 0.05 FOLLOWING also gave 2. The opposite endpoint had changed which precision the planner used for the start. Zero must leave the membership unchanged even under a different interpretation of computed floats. A wider frame cannot drop an existing member.

Patch 38 replaces the test for two unequal doubles with an endpoint-local check near a representable decimal key. It also fixes the separate 0.29 case under the chosen policy of treating the widened single like the decimal key. Between keys the adjustment uses the declared double precision. Patch 33 still checks order when the proposed values would cross.

The 512 cases cover four distances, four input types, both directions, both sort orders, two batch sizes and four spellings or widths of the opposite bound. The 24 differences through patch 37 comprise eight for zero PRECEDING, eight for zero FOLLOWING and eight for widening. The 32 additional misses were all for widened 0.29 and also occurred through patch 33. Both debug and optimized runs on the final review tree gave the expected 512 tag sums, with identical logs. See `endpoints.json`.

To reproduce this specific check using the scratch checkout described in `probes/README.md`, copy `probes/floats/endpoint.rs` into the scratch runner's `src/bin/` and run `cargo run --release --offline --locked --manifest-path "$scratch/runner/Cargo.toml" --bin endpoint --target-dir "$scratch/target"`. The program asserts the expected tag sums and prints the comparisons.

### A printed float and an exact decimal

The text produced by printing a float can differ from its full binary value. A probe pairs each float with its printed value, including padded decimals and a single printed after widening. Through 38, 558 of 800 pairs produced the expected empty frame. An initial change made all 800 work, but the reverse conversion erased real decimal differences. That draft was withdrawn and is omitted. Entry 49 incorporates the first exact-digit guard. Entry 51 supersedes its boundary handling.

At key 2 on the whole-number keys 0, 1 and 2, the frame from one unit PRECEDING to 0.99999999999999999 PRECEDING must include key 1. Converting the decimal to a double makes it look like exactly 1. The withdrawn version copied the shorter distance into both bounds and lost key 1. Of 64 checks it dropped the expected members in 32 and admitted the reversed frame in 32. The first local correction compared normalised decimal digits with the printed value of the float. It passed the whole-key checks but still changed answers near non-integer keys. All 800 printed pairs and the six widened checks matched. All 64 neighbouring-decimal checks matched in both debug and optimized runs.

An extended comparison found 181 failures among 800 generated fractional-key cases on that local correction. It also failed three of six extra hand cases. For example, at a key of 3.0 a frame from text 0.10000000149011612 PRECEDING to the single-precision 0.1 PRECEDING should contain 2.9 under the decimal interpretation. It was empty.

Patch 42 retains an ordered interval when the decimal interpretation puts a key exactly at its boundary and the original inputs permit that order. When a float is paired with exact text or decimal, the planner considers the binary value, its printed value and, for a single, the spelling after widening. It can repair a crossing if one of those readings gives a valid order. Two floats use their actual binary values for that comparison. This is a choice about the meaning of mixed inputs. A strict binary-only interpretation would disagree on some boundary cases.

All 800 generated fractional-key comparisons and the six extra hand cases passed. A mirror repeated them using descending order, FOLLOWING and one-row batches. The original 800 printed pairs and six widened cases are repeated inside both executions and are counted once. `adjacent.json` separates the results. The expanded driver is `probes/floats/float-pairs-b.rs`. Its mirror is `probes/floats/float-pairs-mirror.rs`. Run them the same way as the original float-pairs test, changing the test name to the file stem. In addition to the original checks, look for six hand cases and two groups of 400 per execution. As with the original, inspect the printed results even if the test harness exits successfully.

The first version of 38 also treated 4.2000017166137695 and 4.200003623962402 as the same key on a scale of two, accepting a reversed frame. Patch 41 tightens when the planner can use single precision. The original seed now correctly refuses that frame. The nine-thousand-case totals above refer to the final build.

A separate run of the updated generator used two workers and seed 28124117. In 12,000 trials, 6,511 returned expected rows, 4,185 rejected reversed frames and 1,278 reached conversion limits. The generator marked 26 further rejections as possible errors. All 26 used two different decimal strings. Comparing those digits independently with Python Decimal verified reversed order in every case. The raw pairs are in `printed.json`. For this run use `probes/floats/typed_printed.rs` as a test with `KIND=0 PAIRS=1 FLOATS=1 THREADS=2 N=12000 SEED=28124117` and `--nocapture`. Neither run establishes that every possible offset is supported.

For the two printed-value checks, create the scratch runner’s tests directory if necessary. Copy `probes/floats/near.rs` to the scratch runner's `src/bin/` and `probes/floats/float-pairs.rs` to its `tests/` directory. Run the following commands with the same checkout and dependency cache. The second test prints its comparisons and can succeed even if a comparison is wrong. Check for six passing examples and four groups of 200, with no WRONG lines.

```bash
cargo run --offline --locked --release --manifest-path "$scratch/runner/Cargo.toml" --bin near --target-dir "$scratch/target"
cargo test --offline --locked --manifest-path "$scratch/runner/Cargo.toml" --test float-pairs --target-dir "$scratch/target" -- --nocapture
```

### Scope

Patch 34 is an optional regression-statistics optimization. It is excluded from the patch list, tests and performance claims here. The numbering skips 34 and combines the printed-value change with guard 40 before 41 and 42. The first 38 entries and the first 41 entries have separate reviewer manifests. Applying 34 in a separate index produced tree 69ae2b50b23e77fd895cb6f5dedb57d451f79261, matching the later reviewer manifest on all 44 files. The only two source differences from this packet are sliding_variance/stats.rs and sliding_variance/bounds.rs. Use the saved reference trees at those two intermediate steps only to check patch order.

## Patch order

Use `series` in its recorded order. Sorting the filenames will change it. Every line of `trees.txt` gives the expected staged tree after that patch. Entries 30 and 31, the two files in the optional directory, are included in the reported full build. The separate speed experiment numbered 34 is excluded. Omitting either listed entry produces a different tree.

| Lines | Purpose |
| --- | --- |
| 1–13 | Initial arithmetic and membership changes with eleven follow-ups. The earlier 43-file tree and its 11,415 Rust and 332 SQL results belong to this stage. |
| 14–20 | Local date safety, retained rows, spare allocation accounting, exact decimal tails, elapsed bounds, ordering under negative offsets and equivalent text types. |
| 21–22 | Additional reviewer fixes for dates past the calendar and typed DayTime comparisons. |
| 23–26 | YearMonth, variable-day planning, duration comparisons and elapsed overflow. |
| 27–29 | Mixed wide rounding and provably empty same-side frames, including decimal strings that coerce to the same value. |
| 30–31 | Separate callback tests and the finite first-state merge change. |
| 32–33 | Patches 21 and 22 for zone-specific bounds and intervals between representable keys. |
| 34–37 | Patches 23 to 25 and the small 26 for signed limits, decimal scales, temporal order and extreme exponents. |
| 38 | Patch 27 for typed floats and alternate minimum-day spellings. |
| 39–40 | Separate follow-ups 28 and 29 for exact large fractions and variable clock days. |
| 41 | Patch 30 for calculated float inputs. |
| 42–44 | Patches 31 to 33 limit float adjustments, retain half-precision fractions and preserve bound order. |
| 45–47 | Patches 35 to 37 preserve exact mixed comparisons, distinguish pairs of doubles and bound the rounding step for negative scales. |
| 48 | Patch 38 keeps the interpretation of a widened single at a decimal key independent of the other endpoint. |
| 49 | Printed values with guard 40 included. The withdrawn version of 39 is omitted. |
| 50 | Patch 41 keeps distinct double-precision values near a key in order. |
| 51 | Patch 42 keeps a valid order at the key and checks ambiguous intervals. |

A clean local checkout reproduced the recorded trees. A second order that applied entries 30 and 31 earlier reached the same final tree. Use a fresh disposable checkout with matching fixtures and set `checkout` to its absolute directory. Run these commands from this folder.

```bash
set -euo pipefail
shasum -a 256 -c SHA256
test "$(git -C "$checkout" rev-parse HEAD)" = 85e8473299397884bec463222a8f6e30d8e7480b
test -z "$(git -C "$checkout" status --porcelain)"
while read -r want path; do
    git -C "$checkout" apply --index --whitespace=error-all "$PWD/$path"
    test "$(git -C "$checkout" write-tree)" = "$want"
done < trees.txt
git -C "$checkout" diff --cached --check
```

The changes remain staged for inspection. The instructions under `probes/README.md` reproduce the smaller checks without changing upstream sources.

## Limits

Generated typed controls also include intentionally incompatible types and offsets outside the precision of the key. These can be rejected. The successful tests do not establish support for all such expressions.

The tests ran locally on macOS 27.0 arm64 with Rust 1.99.1. Clippy and Linux are unchecked. The local toolchain lacks cargo-clippy. Large debug test binaries produced a linker warning about unwind data. Dynamic callback tests cover the rebuilt FFI boundary. Both FFI producer and consumer must be rebuilt because the two added callbacks change the binary layout.

The included first-merge patch covers a finite first partial copied into an empty accumulator. Arbitrary nonempty merges still use floating-point aggregate states. The serialized sum of two values near 1e308 can overflow even when the mean is representable. A correct direct window answer does not guarantee exact reconstruction from every exported state. Experimental sharing and speed changes stay outside this series.
