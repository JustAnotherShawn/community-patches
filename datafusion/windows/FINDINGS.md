# Findings by operator

[Overview](./) · [Four small controls](examples/) · [Patch order and measurements](review/) · [Historical reproductions](history/)

Use the line numbers in [series](review/series) below. Some files retain earlier experiment numbers, so lines and filenames differ. The results refer to the full tree `cfc1a92d` unless a different build is named. Changes to our own intermediate patches are identified separately.

## Arithmetic, aggregate state and FFI

| Finding | What changes | Series lines |
| --- | --- | --- |
| [#28099](https://github.com/apache/datafusion/issues/28099) · dropping a finite outlier leaves a wrong mean or squared deviation | Use reversible current-frame sums, squares and cross-products for the covered non-distinct Float64 functions. This includes `SUM`, `AVG`, population and sample variance, standard deviation, covariance, correlation and regression statistics. A negative residual can become NaN under a square root. A positive one can silently pass a sign check. | 1 |
| [#26222](https://github.com/apache/datafusion/issues/26222) · one active NaN or infinity poisons later frames | Track active special values separately. A temporary overflow in the displayed result also must not destroy the finite total needed after a retraction. | 1 |
| Reversing execution, growing a frame, or evaluating a whole partition can choose different arithmetic | Evaluate supported windows using the same arithmetic after input coercion. For `[1,1e20,-1e20]` the final sum is 1. An observer that needs partial state still receives the ordinary aggregate representation. | 1–2 |
| Foreign aggregates could lose their empty-input result | A foreign `COUNT` returned NULL in a no-match scalar subquery and could produce a NULL in a non-nullable window column. Forward default values. A second callback keeps the new growing-window behavior consistent across FFI. | 2–3, 30 |
| Merging a finite first partial into an empty accumulator can overflow an intermediate product before multiplication by zero | Copy the first finite state into the empty destination. The check covers ten corrected results. Arbitrary merges of two nonempty, rounded partials remain a separate problem. | 31 |

Converting the input to decimal can still lead to Float64 inside the variance calculation. The arithmetic here operates on the converted binary input. Exact decimal input semantics would need separate support. Finite totals have a fixed maximum size for binary64 and a 64-bit row count. The common path stores a shifted integer when it fits. Large intermediate results use wider storage and evaluation can use temporary big integers. This avoids storing a partial variance for every row.

## Keys, frame membership and streaming

| Finding | What changes | Series lines |
| --- | --- | --- |
| [#28063](https://github.com/apache/datafusion/issues/28063) · dictionary offsets and zero distance | Search using the underlying ordered values. Keep search, completion and pruning consistent. A finite target beyond the key domain must not accidentally include NULLs. | 4–5, 8, 10 |
| [#26689](https://github.com/apache/datafusion/issues/26689) · nested logical NULLs split peers | A NULL dictionary key and an index pointing to a NULL value can represent the same list. Compare logical keys for `GROUPS`, `RANK` and `DENSE_RANK` across batches, including when another expression changes the physical operator. | 4 |
| The same encoding difference starts a second partition | Normalize the saved partition key where a nested dictionary is possible. Exercise sorted, partially sorted and interleaved input. [Partition control](review/probes/split-partition.sql). | 6 |
| Integer underflow, overflow and mixed offset types | Treat a bound below the lowest key as below that key. Clamping to zero can admit a spurious zero. Keep `120 − 200 = −80` for Int8 keys. Preserve the offset carried by typed DataFrame and Substrait plans. | 4, 8, 10 |
| A negative component makes `PRECEDING` reach into future rows | Check the actual target before returning a streaming result. A negative or mixed offset can also put the current row outside the frame. Avoid deriving sort order from a false inclusion or monotonicity assumption. | 12–13, 19 |
| Retained rows and allocated capacity | Prune with a conservative bound when a frame can move backwards. Account for spare allocation capacity. The direct retention control kept 50 rows in each of 16 variants. | 12, 15–16 |

The 160 typed plans gave 59 correct results on stock and 20 on our first combined version. That attempt broke 42 stock-valid cases. The final build passed all 160. This is one reason we kept stock and early controls throughout.

## Calendars, elapsed time and precision

| Finding | What changes | Series lines |
| --- | --- | --- |
| Calendar bounds cross during execution | On 1 March 2025, one month back is 1 February while 30 days back is 30 January. A start after the end means an empty frame for this row. Stock could panic with length overflow. | 7, 10 |
| A timestamp frame can move backwards as input advances | Subtract one month from 28 March 20:00, then 29 March 05:00. Both land on 28 February and the second lands **15 hours earlier**. Previously pruned rows may re-enter. The initial hourly study found 69 wrong counts in 1,680 rows, off by up to 23. The change coordinates row search, aggregate updates, retention and ordering. | 12, 14–15, 19 |
| Large date and timestamp values exceed a calendar library's range | A one-hour lookup at the largest microsecond timestamp counted 4 instead of 1. Keep the target wide, including for mixed calendar and elapsed shifts, and avoid turning a conversion error into an unbounded frame. [Finite](review/probes/far-dates.sql) and [streaming](review/probes/far-dates-streaming.sql) cases. | 5, 14, 18, 21, 26–27 |
| Interval component order disagrees with elapsed order | Compare complete durations when the key type is known. Handle YearMonth, DayTime, duration units, mixed day and month intervals, signed minima and overflow during negation. Reject definite reversals and evaluate date-dependent crossings on each row. | 9, 22–27, 34, 36, 38, 40 |
| A civil day can differ from 24 hours | Shift months and days in local time. Allow for skipped or repeated times and use zone-specific limits in planning. The pinned 597-zone census found a largest spread of 25½ hours. Pruning uses 26 hours. Recheck with timezone data updates. | 14–15, 24, 27, 32, 40 |
| Offsets finer than the key select an extra row or lose a valid one | Round each endpoint toward the permitted interval, retain significant decimal tails and preserve empty gaps between two keys, including NULL peers. Treat equivalent text types and interval spellings consistently. | 11, 17–18, 20, 27–29, 33–40 |
| Calculated, widened or printed floats change membership or validation | Preserve half-precision values, bound the adjustment of computed offsets, compare mixed decimal scales and exact binary values, keep distinct endpoints ordered and make a zero-bound rewrite leave the opposite endpoint unchanged. | 35, 37–39, 41–51 |

### What caught our own regressions

- A patch that fixed all four calculated-float examples still missed 64 of 144 boundary cases and accepted 16 reversed pairs. Later changes restored 144/144 and kept all 16 valid and all 16 reversed cases on the right side of validation.
- Changing `CURRENT ROW` to zero `FOLLOWING` had changed which rows a widened Float32 start selected. Another intermediate version mistook two distinct doubles near 4.20 for the same boundary. We tested the printed decimal, its padding, the full binary value and both sort directions.
- A short correction missed 181 of 800 generated fractional-key comparisons and three of six hand cases. Both the full set and its descending, one-row-batch mirror passed on the final candidate. [Iteration details](review/#calculated-offsets-and-strict-boundary-checks).
- A row count can still pass after two rows swap. Distinct powers of two as row values let a sum identify the actual members. This provided an independent check of the numeric and temporal boundaries.

### Additional evidence

| Same inputs across builds | Stock | Candidate |
| --- | ---: | ---: |
| Extreme elapsed nanoseconds with calendar components | 480 wrong of 770 | 770 matched |
| Fractional same-side frames and controls | 72 wrong of 96 | 96 matched |
| Equivalent interval spellings | 356 wrong and 16 rejected of 448 | 448 matched |
| Temporal ordering | 38 reversed admitted and 22 valid refused of 120 | 76 allowed and 44 rejected as expected |

A second local review on the same final sources reported the following checks. These are separate observations. The supplementary harnesses and raw machine logs are outside this packet. Counts overlap, so please keep them separate from the automated suite totals.

- 42,000 repeated analyzer and optimizer runs with stable plans, 18,000 dictionary/plain pairs, and 18,000 protobuf plan round trips.
- 16.2 million calendar values, 160,000 fine-offset and long-decimal queries, 446,000 floating-point statistics values, 179,000 nested-key values, 457,000 frame values and 34,800 limit, direction and zone queries. No wrong results reported in those groups.
- A separate daylight-saving comparison flagged **8 of 19,200** rows. Each target was a nonexistent 02:00. The candidate uses the pre-transition offset for a skipped local time and the second occurrence for a repeated time. The difference is recorded so reviewers can decide which convention they want.
- A quiet repeat of the 100,000-row, 8,192-wide nine-statistic test gave 112 ms on stock and 325 ms on the candidate. Accuracy counts repeated. [Full timing protocol](review/#what-this-costs-on-100000-rows).

## Open questions

1. **Validation.** The smaller optimizer change avoids a direct big-integer dependency in that crate. It accepts 148 reversed pairs with exponents beyond i64 whose values lie strictly inside the same decimal gap. They return empty finite frames with the expected NULL peers. A strict rejection requirement would fail those cases. [Keep the strict test](review/probes/strict26.py).
2. **Precision policy.** A computed float cannot reveal the user's original intent. Very close values can tie under the proposed tolerance. Exact decimal text or a typed decimal makes the intended boundary explicit. In two separate generated runs 881 of 9,000 and 1,278 of 12,000 reached conversion limits. Unsupported combinations include some duration/interval pairs, fractions on integer keys and out-of-domain values. An error is recorded separately from a correct result.
3. **Compatibility.** The two new `FFI_AggregateUDF` callbacks change its binary layout. Rebuild both sides together at a compatible version boundary. The dynamic tests cover rebuilt libraries. Nonempty exported partials retain rounding and overflow limits.
4. **Cost.** The arithmetic uses bounded state per accumulator. Frame buffers, temporary calculations and partition count still matter. On 200,000 hourly rows the median peak process RSS with a wide 23-hour interval was 42.000 MiB versus 47.047 MiB on an earlier prototype. The shorter encoding used 41.859 MiB. Both include registration. This is a prototype comparison, with no stock memory claim.
5. **Portability.** macOS arm64 was tested. Linux and Clippy remain unchecked. Nine Rust tests were ignored. The full suite breakdown, warnings and generator outcomes are in [the review notes](review/) and [evidence](review/evidence.json).
