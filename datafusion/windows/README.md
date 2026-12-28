# Can a row still change an answer after it has left the window?

Yes. Give stock DataFusion `[1100000000,41,41]` and ask for the population standard deviation of the last two values. **It reports 8 for [41,41].** Leave out the first value and it reports 0. The proposed changes give 0 either way.

We picked up [#28099](https://github.com/apache/datafusion/issues/28099) for the numerical puzzle. Testing the answer meant checking both **which rows belong** and **what the arithmetic does with them**. That took us through the four reports under “Window functions and frames” in [#28354](https://github.com/apache/datafusion/issues/28354), the planner, streaming execution and the aggregate interface.

[One combined patch](candidate.patch) · [51 ordered review steps](review/series) · [Run four examples](examples/) · [History back to 2022](history/) · [Measurements and limitations](review/) · [Full list of findings](FINDINGS.md)

This is a candidate for discussion on [DataFusion 85e84732](https://github.com/apache/datafusion/commit/85e8473299397884bec463222a8f6e30d8e7480b). The 51 files are steps in the investigation, including tests and corrections to earlier work. The final diff touches 44 files. The separate speed experiment is excluded.

## The four reports, side by side

| Report | Stock on the small control | Candidate and independent expectation |
| --- | --- | --- |
| [#28099](https://github.com/apache/datafusion/issues/28099) · finite values leave a trace | Identical last five rows give 2457.6000003814697 or 8.640000343322754. After 1e20 leaves, `[1,2,3,4,5]` gives 2.4178516392292585e23. | 8.64 for both histories. 2 for 1 through 5. Zero standard deviation for `[12,12]` after 4. |
| [#26222](https://github.com/apache/datafusion/issues/26222) · expired infinity and NaN | `SUM` and `AVG` both fail the finite answers at rows 4 and 7. | 5 and 2.5, then 9 and 4.5. Exceptional values still affect active frames. |
| [#28063](https://github.com/apache/datafusion/issues/28063) · dictionary `RANGE` | Tags in [20,30] sum to 15. All five zero-distance counts are 0. | Tags 4 + 8 give 12. Counts are 2,2,1,1,1. |
| [#26689](https://github.com/apache/datafusion/issues/26689) · nested NULL peers | Adding `PERCENT_RANK` changes one rank from 4 to 3. Two logical peers get group sizes 1 and 1. A separate partition counter restarts at 1. | Rank 3 and dense rank 2 either way. Group sizes 2 and 2. Partition counts advance from 1 to 2. |

[Actual outputs and expected-value checks](examples/check.py) · [Recorded results](examples/results.json)

## Why the fix spans several operators

**Arithmetic.** A good online update can lose information that a later subtraction needs. We keep reversible sums, squares and cross-products of the binary64 inputs, count exceptional values separately and round at evaluation. The fast path uses small integers where possible. A wide calculation can finish early if both bounds round to one result. Retained numerical state is bounded independently of frame width. The execution engine still has to retain rows and can use more memory per active partition.

**Membership.** Apply distances to the underlying dictionary values. Compare logical keys consistently across batches, groups, rank and partition boundaries. Keep finite offsets distinct from unbounded frames, even beyond the key's range. An end before the start can mean an empty frame. At month end a previously excluded row can re-enter. Those rules affect when a stream can emit a result, prune rows or claim sorted output.

**Where to start reviewing.** [The arithmetic change](review/handoff/01-window-arithmetic.patch) and [the initial frame change](review/handoff/02-window-frames.patch) show the two ideas. Use the **full** candidate to run the checks. [The findings by operator](FINDINGS.md) distinguish stock failures from issues caught in our own iterations.

## Evidence and cost

Local macOS 27.0 arm64, Rust 1.99.1, 28 December 2026. [Suite breakdown](review/evidence.json) and [benchmark details](review/#what-this-costs-on-100000-rows) cover the full candidate.

- 11,423 Rust tests passed, 9 ignored, 0 failures in the listed suites. All 332 SQL logic files passed. Seven additional dynamic FFI checks passed.
- 3,327,480 numerical comparisons, 408,576 nested-key cells over 672 queries, 28,288 interaction checks, 44,520 streaming checks and 160 typed-offset cases matched. These suites overlap.
- 28 forced spills with 200,000 rows each and 57 comparisons with state observation on and off passed.
- On 100,000 rows, nine statistics and two widths, all 1,800,000 output positions matched independent integer-based references, including eight expected NULLs. The data deliberately starts with an outlier. The frequency in production depends on the input.

| Median elapsed time on 100,000 rows | 512 rows, stock → candidate | 8,192 rows, stock → candidate |
| --- | ---: | ---: |
| VAR_POP | 9.91 → 12.55 ms | 10.02 → 12.51 ms |
| SUM and AVG | 23.07 → 26.62 ms | 22.43 → 25.99 ms |
| All nine statistics | 119.98 → 239.74 ms | 118.35 → 328.95 ms |

The wider nine-statistic query took about 2.78 times as long. In the 512-row variance query stock was off by more than one part per million on **all 99,488 frames** after the outlier left. The first should have been about 3,325.41 and stock returned 4.72e21. [Workload](review/workload.py) · [Timings](review/workload.json) · [Remaining six columns](review/check-six.py)

**Review decisions.** The FFI layout changes and requires both sides to rebuild. Mixed float and decimal offsets need an interpretation policy. In 148 deliberately extreme reversed cases the planner accepts an empty finite interval and retains NULL peers where strict validation would reject the expression. Ordinary grouped and exported partial states have separate precision limits. Linux and Clippy remain unchecked. See [open questions](FINDINGS.md#open-questions) before adopting any changes.

## Apply the patches

Choose one route. Use a clean disposable Apache DataFusion checkout, with `checkout` set to its absolute path. Start here in `datafusion/windows`. The commands leave the diff staged for inspection. The expected value is a **Git tree ID** for the staged checkout.

```bash
set -euo pipefail
shasum -a 256 -c SHA256
test "$(git -C "$checkout" rev-parse HEAD)" = 85e8473299397884bec463222a8f6e30d8e7480b
test -z "$(git -C "$checkout" status --porcelain)"
git -C "$checkout" apply --index --whitespace=error-all "$PWD/candidate.patch"
git -C "$checkout" diff --cached --check
test "$(git -C "$checkout" write-tree)" = cfc1a92de5ada78ef6d59c5baaba48a71726218f
```

For incremental review follow [the recorded series](review/#patch-order) in a fresh checkout. Use the recorded sequence, including the two entries in `optional/`. Sorting filenames changes the order. Both routes have the same expected tree. The [small controls](examples/) are the quickest way to compare with an untouched checkout.

## Thanks

Thanks to the original reporters and everyone testing the examples. In [the variance thread](https://github.com/apache/datafusion/issues/28099) Ryker-shi supplied the matching final frames, akupchinskiy connected the other aggregates and suggested exact sums, alamb raised the decimal question, jisongmuli supplied the small-integer decision case and darshpatel1052 explored partial states and the memory trade-off. See also mvanhorn’s [#26784](https://github.com/apache/datafusion/pull/26784) on non-finite values and Wali05’s [#28093](https://github.com/apache/datafusion/pull/28093) on working with dictionary values.

These are independent proposed modifications to Apache DataFusion. The upstream [license](LICENSE.txt) and [notice](NOTICE.txt) are included. Please take whichever tests, measurements or changes are useful.

Assisted by OpenAI Codex
