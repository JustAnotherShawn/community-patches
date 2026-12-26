# DuckDB #30652 · Why two adjacent pages can skip a row

With all optimisers enabled, two consecutive one-row queries returned **34404 then 34406**. The missing ID was still in the table. Changing the offset by one changed the execution plan.

Thanks to [9iang22 for isolating the partitioned sort](https://github.com/duckdb/duckdb/issues/30652). We reproduced the original example and this pagination case on macOS arm64 with v2.0.1 and [main at 0a7e8df597](https://github.com/duckdb/duckdb/commit/0a7e8df597f639b8e9d582962b9ae329a76e38e9).

[Reproduce in SQL](single-exception.sql) · [Inspect the plans](plan-check.sql) · [Five-line experiment](duckdb-30652.patch) · [Regression test](partitioned_execution_prefix_order.test) · [Results and build steps](Verification.md)

## Try it

In a fresh DuckDB session, run the following with one worker and the default optimisers. The last row has the smallest string. Its ID must come first, followed by 0, 1, 2 and so on. The integer tie-breaker makes the order unique.

```sql
SET threads = 1;
CREATE TEMP TABLE exceptional AS
SELECT i::INTEGER AS b, 'aaaaaaaaaaaaBxxx' AS fixed,
       IF(i = 4915199, 'aaaaaaaaaaaaAxxx', 'aaaaaaaaaaaaBxxx') AS varied
FROM range(4915200) AS r(i);

SELECT b FROM exceptional ORDER BY varied, b LIMIT 1 OFFSET 34405;
SELECT b FROM exceptional ORDER BY varied, b LIMIT 1 OFFSET 34406;
```

| Offset | Expected ID | [Stock plan](results/main-stock-plan.txt) | [With exact bounds required](results/main-guard-plan.txt) |
|---:|---:|---|---|
| 34405 | 34404 | 34404 · Top N | 34404 · Top N |
| 34406 | 34405 | 34406 · two sorted partitions | 34405 · one sort |

## How the assumptions compound

1. The strings first differ at byte 13. Their stored 12-byte minimum and maximum prefixes are identical.
2. [Partitioned execution](https://github.com/duckdb/duckdb/blob/0a7e8df597f639b8e9d582962b9ae329a76e38e9/src/optimizer/partitioned_execution.cpp#L183-L227) treats that match as proof the first key is constant. It chooses partitions using the second key. Each partition sorts correctly, but the row that belongs first overall sits in the second partition.
3. The two requests straddle the [Top N cut-off](https://github.com/duckdb/duckdb/blob/0a7e8df597f639b8e9d582962b9ae329a76e38e9/src/common/sort/topn_heap.cpp#L335-L347). The switch exposes the error. A row count still passes.

The original equality check predates the exactness flags. [The history and controls](Investigation.md) explain why checking UTF-8 validity or storing a longer prefix leaves room for this error. It even occurs when DuckDB estimates the distinct count correctly.

## What helped

Requiring **both string bounds to be exact** before using equality to discard a partitioning key restored the expected order in our tests. The trade-off is that a truly constant long string with truncated bounds can lose a useful split. See the [measurements on v2.0.1](v2.0.1/README.md) for how the two plans used memory.

On the guarded main build, [526 optimiser and ordering tests](Broader-tests.md) passed, with one existing partial skip. The slow partitioning test, all 250 smoke tests and six extra configurations of the new test also passed. These were local checks.

A check worth repeating elsewhere is to change one value just beyond the stored prefix, then compare ordered IDs on each side of a plan change. Estimates are useful for costing plans. With a fully specified order, the plan chosen should never change which records a page returns.

Independent local experiment for discussion. [DuckDB licence](DuckDB-LICENSE.txt)

Assisted by OpenAI Codex with reproduction, the local change, testing and documentation.
