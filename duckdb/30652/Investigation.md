# Why the error can be hard to spot

## How the checks evolved

The sequence below comes from the linked changes. It explains why the current fix can be small and why the same class of error is worth checking elsewhere.

| Change | What it tells us |
|---|---|
| [Partitioned execution, #22336](https://github.com/duckdb/duckdb/pull/22336) | The original equality check compared the stored string bytes. It predates the exactness flags. |
| [UTF-8 handling, #22447](https://github.com/duckdb/duckdb/pull/22447) | A prefix can end inside a multibyte character. A valid prefix can also be incomplete. The ASCII example passes the validity check. |
| [Exact versus truncated bounds, #22649](https://github.com/duckdb/duckdb/pull/22649) | This supplied a way to distinguish complete endpoints. The partitioning equality check continued comparing bytes alone. [Constant propagation](https://github.com/duckdb/duckdb/blob/0a7e8df597f639b8e9d582962b9ae329a76e38e9/src/optimizer/statistics/expression/propagate_function.cpp#L81-L90) already checks exactness. |
| [Longer stored prefix, #22692](https://github.com/duckdb/duckdb/pull/22692) | Increasing the native prefix from 8 to 12 bytes moved the point at which different values can become indistinguishable. The assumption was already present. |
| [Coverage, #24520](https://github.com/duckdb/duckdb/pull/24520) and the [UTF-8 crash regression](https://github.com/duckdb/duckdb/blob/v2.0.1/test/optimizer/partitioned_execution.test_slow#L306-L321) | Short strings and an integer first key exercise other paths. The crash test counts rows, which is appropriate for that purpose. Reordering the same rows preserves the count. |

## Separate the trigger from the cause

The [Top N optimiser](https://github.com/duckdb/duckdb/blob/0a7e8df597f639b8e9d582962b9ae329a76e38e9/src/optimizer/topn_optimizer.cpp#L40-L52) considers LIMIT plus OFFSET. For this fixture, 0.7% of 4,915,200 is 34,406.4. The two requests need 34,406 and 34,407 rows, so the second crosses the threshold for a full sort. Both plans must agree about ordering. The estimated cardinality affects the Top N cut-off. Once a full sort is selected, the number of row groups and workers affects whether that sort splits.

In the 4,915,200-row example both columns report one estimated distinct value. Exact counts give one and two. In a separate 4,792,321-row [control](v2.0.1/boundaries.csv), the estimate for the varied column is already **two** and the stock result is still wrong. The code tests equality of the stored bounds. Improving distinct-count estimation alone would leave that test unchanged.

## What the guard costs

The guard only changes the proof of equality in a shared helper. It leaves string range comparisons and numeric handling alone. With compressed materialisation disabled to isolate that helper, a genuinely constant 16-byte string lost its split. Exact 5-byte and 12-byte constants and a numeric constant retained theirs. Compare the [stock plans](results/main-stock-constants.txt) and [guarded plans](results/main-guard-constants.txt).

The [release measurements](v2.0.1/README.md) compare two plan choices on the same release wheel. A single sort used more peak buffer memory with room to spare and ran faster on this particular workload. These timings do not measure the patch directly. [Grouping and window controls](group-window.sql) also returned the expected values on both revisions, before and after the change. Those operators can partition on any eligible grouping key. ORDER BY must respect the leading key.

## A pattern to reuse

When a new statistics format distinguishes exact, truncated or unknown values, check consumers that use equality to remove work. For a deterministic order, vary one byte at the prefix boundary, keep a unique tie-breaker, and compare actual IDs before and after a plan change. A separate forced-sort case keeps coverage if a future cost threshold changes.
