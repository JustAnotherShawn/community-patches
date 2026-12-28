# When did an expired row first change the answer?

We went back to the release that shipped custom frames, **[DataFusion 13.0.0, 6 October 2022](https://github.com/apache/datafusion/blob/85e8473299397884bec463222a8f6e30d8e7480b/dev/changelog/13.0.0.md#L173)**. We ran the Rust crate. Both examples from [#28099](https://github.com/apache/datafusion/issues/28099) already failed. The underlying problem with sliding variance was present from the start. Different window features arrived at different times.

## Try changing just the expired row

Run [then.sql](then.sql) twice. On the second run change the first value from `100000000000000000000` to `0`. Inspect the last row. Both frames contain exactly `[1,2,3,4,5]`. Their mean is 3 and the squared deviations sum to 10, so the population variance must be 2.

| Last frame | Earlier row | 13.0.0 | 16.0.0 | Expected |
| --- | ---: | ---: | ---: | ---: |
| [1,2,3,4,5] | 1e20 | 2.4178516392292585e23 | 2.4178516392292585e23 | 2 |
| [1,2,3,4,5] | 0 | 2 | 2 | 2 |
| [12,12] | 4 | −3.552713678800501e−15 | −3.552713678800501e−15 | 0 |
| [12,12] | 12 | 0 | 0 | 0 |

**Why the old SQL ends in `1 FOLLOWING`.** On 13.0.0 the first row of a `CURRENT ROW` frame triggered a separate singleton error. Adding one following row avoids that. There is no following row at the end of the partition, so the final frame is unchanged. On 16.0.0 we reproduced both errors with both endings.

[13.0.0 results](v13/results.txt) · [16.0.0 results](v16/results.txt) · [Python samples](python-results.txt) · [Stock and candidate replay](replay.json)

## How it got there

- **January 2022** · [#1525](https://github.com/apache/datafusion/pull/1525) added variance and standard deviation. A running mean and a sum of squared deviations are useful for adding values and combining partial results.
- **September 2022** · [#3570](https://github.com/apache/datafusion/pull/3570) added custom frames. The [window loop](https://github.com/apache/datafusion/blob/65a5c6bcdd27e6b9677af3071f65901dc4230800/datafusion/physical-expr/src/window/aggregate.rs#L394-L412) adds incoming values before retracting expired ones. The [inverse update](https://github.com/apache/datafusion/blob/65a5c6bcdd27e6b9677af3071f65901dc4230800/datafusion/physical-expr/src/aggregate/variance.rs#L241-L259) subtracts a rounded product from an already rounded total. Subtraction cannot recover bits lost on the way in.
- **October 2022** · We compared the merge and 13.0.0. The whole window aggregate file matched byte for byte. The variance source before `#[cfg(test)]` also matched. The [original range code](https://github.com/apache/datafusion/blob/65a5c6bcdd27e6b9677af3071f65901dc4230800/datafusion/physical-expr/src/window/aggregate.rs#L163-L176) also called out overflow handling. That is useful history for the boundary tests, without dating the dictionary issue to this release.
- **January 2023** · [#4848](https://github.com/apache/datafusion/pull/4848) connected the existing variance and standard-deviation retraction code to the sliding interface after a refactor. [16.0.0](https://github.com/apache/datafusion/blob/85e8473299397884bec463222a8f6e30d8e7480b/dev/changelog/16.0.0.md#L54) includes that work.
- **Later samples** · The Python packages 20.0.0, 35.0.0, 50.0.0, 54.0.0, 55.0.0 and 56.0.0 reproduced both variance failures with `CURRENT ROW`. The 55.0.0 wheel reports core 55.2.0. We sampled versions and did not bisect every intervening commit.
- **Newer functions** · [#22764](https://github.com/apache/datafusion/pull/22764) enabled sliding covariance and correlation in [55.0.0](https://github.com/apache/datafusion/blob/85e8473299397884bec463222a8f6e30d8e7480b/dev/changelog/55.0.0.md#L354). With just `(1,4)` and `(2,2)` left, dropping `(1e9,1e9)` changed correlation from −1 to +1, population covariance from −0.5 to 64 and slope from −2 to +1 on the 55 and 56 samples. The candidate recovered all three values.

## The example we liked most

Take `[1100000000,41,41]` with a two-row window. At the last row the mean of the two remaining values is exactly 41. Stock gives **standard deviation 8**. The candidate gives **0**.

Even the intermediate means are exact here. The two squared terms that should cancel are both 806666606533334454 in exact arithmetic. In binary64 the stored total is 806666606533334528 and the product subtracted is 806666606533334400. The residual is 128. Divide by two for variance 64, then take the square root. This is why clamping negative variance cannot fix the problem. [Run the SQL](one-more-row.sql).

We also tried all 10,000 ordered pairs `a,b` from 1 to 100. Each partition was `[a,b,b]` with a two-row window. The last two values are identical by construction.

| Final frame [b,b] | Exactly zero | Negative variance and NaN standard deviation | Positive variance |
| --- | ---: | ---: | ---: |
| Python 20 and 56, each | 3,334 | 3,331 | 3,335 |
| Stock 85e84732 | 3,334 | 3,331 | 3,335 |
| Candidate cfc1a92d | 10,000 | 0 | 0 |
| Filter out a before windowing, every run | 10,000 | 0 | 0 |

This is a deliberately constructed grid. It measures this family of inputs only. The two-row control shows what happens when nothing has to be subtracted.

## Repeat the checks

From this directory, with the Rust dependencies available, run the pinned historical probes. The recorded outputs condense the 13.0.0 singleton errors. The public probes omit an unrelated fixture at the end of the original runs.

```sh
cargo run --locked --manifest-path v13/Cargo.toml
cargo run --locked --manifest-path v16/Cargo.toml
```

Run `probe.py` inside an isolated environment for each Python package. For the 20 and 56 grids, run `survey.py` with PyArrow available. The saved excerpts omit installation paths and unsupported older pair-function diagnostics.

For the modern comparison use [the two qc builds](../examples/). The driver generates a temporary input table, checks all 10,000 partition IDs and the controls, then reports both builds.

```sh
python3.12 -B replay.py "$stock/target/release/qc" "$candidate/target/release/qc" > new-replay.json
diff -u replay.json new-replay.json
```

[Back to the four reports](../)
