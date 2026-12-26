# DuckDB #30652 | When a shortened string changes a query result

macOS arm64, DuckDB v2.0.1, 26 December 2026. Credit to [9iang22 for narrowing the original report](https://github.com/duckdb/duckdb/issues/30652) to partitioned execution. Assisted by OpenAI Codex with testing and analysis.

**Finding.** Equal prefixes can describe two different sort keys. Statistics that help pick an efficient plan cannot prove equality unless they preserve enough information. A five-line guard fixed the cases tested here. This is a local experiment. No pull request or upstream correction is implied.

## Start with one changed string

Run single-exception.sql in a fresh connection. Of 4,915,200 strings, only the last sorts ahead of the rest. Both columns have the same reported statistics, including an estimated one distinct value. An exact count gives one and two. See single-stock.txt and single-patched.txt. The exception puts the largest ID at position zero. Each following zero-based position j should then contain ID j minus one. The adjacent requests on stock skipped ID 34405. The guard restored it.

In the larger trial (defaults.py) the input was written with one worker, checkpointed and reopened. For the read, the machine chose ten threads. All optimisers were enabled and the memory limit was set to 1,500 MB. There were 49,152,000 rows and one exceptional string at ID 49151999. At offset 344065 the official Python wheel twice returned ID 344065. Disabling only partitioned execution twice returned the correct ID 344064. The separately built stock and guarded CLIs returned 344065 and 344064 respectively. No storage loss was observed. See defaults.txt.

## Why it can disappear on retest

The examples use ascending integer IDs as the second key and ordinary 122,880-row groups. DuckDB considers partitioning once estimated cardinality reaches 4,194,304. For this layout the first split targets 32 groups per configured worker. Each group contributes two endpoints. The end-of-range heuristic compares the number of remaining endpoints to half the minimum group count. With one worker, 39 groups leave 14 endpoints after the first 32, below 16. The next row creates a 40th group with enough endpoints to split. With two workers, this happens on group 80. These are fixture-specific thresholds. The unit difference between endpoints and groups merits a separate review. Changing the threshold would just move the incorrect results.

| Query threads | Last unsplit size tested | First split size tested | Original output at second offset | Correct output |
|---:|---:|---:|---:|---:|
| 1 | 4,792,320 | 4,792,321 | 33546 | 33545 |
| 2 | 9,707,520 | 9,707,521 | 67952 | 67951 |

The original query also disabled TopN. We instead chose adjacent offsets that cross its plan threshold with all optimisers enabled. In these queries LIMIT + OFFSET must exceed both 5,000 and 0.7% of the estimated cardinality for the ordinary sort to be used. Sources include the [partition rules](https://github.com/duckdb/duckdb/blob/v2.0.1/src/optimizer/partitioned_execution.cpp), [TopN rule](https://github.com/duckdb/duckdb/blob/v2.0.1/src/optimizer/topn_optimizer.cpp#L39-L54) and [sampling logic](https://github.com/duckdb/duckdb/blob/v2.0.1/src/storage/statistics/distinct_statistics.cpp#L109-L144).

## Cost when a long string really is constant

A table containing exactly one 16-byte value repeated 11,796,480 times and a sequential integer was saved and reopened. Every query sorted both columns. Each pair ran in alternating order with separate connections, one worker and one warm-up pair. Medians cover six measured pairs per setting. Units are decimal MB. The timing uses DuckDB's profiled query time without transferring all result rows into Python. Every sort reported the expected total row count. Earlier separate correctness tests compare every ID in four 4.79M-row cases.

**These are plan comparisons.** The release wheel timed the default plan and a plan with partitioned execution disabled for this query. The actual stock and candidate CLIs independently confirmed a split versus a single sort at each memory setting. Those CLI builds favour correctness testing and were not used for performance claims. Peak buffer memory measures DuckDB buffers. Process RSS includes other memory too.

| Memory limit | Split time | Single-sort time | Split peak buffers | Single-sort peak buffers |
|---:|---:|---:|---:|---:|
| 2,000 MB | 331.3 ms | 273.6 ms | 223.6 MB | 290.8 MB |
| 350 MB | 396.8 ms | 278.5 ms | 223.6 MB | 290.3 MB |
| 260 MB | 473.6 ms | 334.1 ms | 222.5 MB | 259.9 MB |
| 220 MB | 659.1 ms | 374.9 ms | 220.0 MB | 219.9 MB |

Both plans spilled to temporary storage under the two smallest budgets. At 220 MB the split plan reported about 303 MB cumulatively spilled, versus 77 MB for the single sort. A higher peak with spare memory does not automatically predict more spilling. See disk.csv for individual trials. The 260 MB control was run after the other three. The timing script reproduces all four in one pass.

The additional in-memory experiment in measure.csv covers one and two workers, partial fetches and reversed integer order within each group. For the one-row queries the timing covers the execute and fetch. For full results it uses profiled query time. Memory counters are from the profiled executions. With two workers at 4,792,321 rows both default and disabled configurations already used the same single-sort plan.

## Why a small correction was possible

[The original optimiser](https://github.com/duckdb/duckdb/pull/22336) merged on 29 April 2026. [A follow-up](https://github.com/duckdb/duckdb/pull/22447) addressed UTF-8 validity on 5 May. The [exact versus truncated flag](https://github.com/duckdb/duckdb/pull/22649) followed on 14 May, then [the storage prefix grew from 8 to 12 bytes](https://github.com/duckdb/duckdb/pull/22692). [Coverage added in August](https://github.com/duckdb/duckdb/pull/24520) used short strings and an integer leading sort key. The [long-string check](https://github.com/duckdb/duckdb/blob/v2.0.1/test/optimizer/partitioned_execution.test_slow#L306-L321) counts rows after sorting. A permutation preserves the count. This chronology explains the gap without attributing any intent to maintainers.

Existing [constant propagation](https://github.com/duckdb/duckdb/blob/v2.0.1/src/optimizer/statistics/expression/propagate_function.cpp#L78-L83) already checks both endpoints for exactness. The candidate applies the same rule locally. It leaves the split available for genuinely exact same-value bounds. For shortened bounds, an approximate distinct count, matching lengths or a sample cannot substitute for proof. A future optimisation could retain a verified full value during ingestion and merge it only if every segment agrees, with invalidation on updates. That design has not been implemented or measured.

## Reproduce

See [build instructions and earlier regression results](Build-and-regression.md) for the two local binaries and focused tests. Run in this directory using Python 3.12, a fresh virtual environment and duckdb==2.0.1. Work in a copy outside the repository. The correctness and disk scripts overwrite boundaries.csv and disk.csv respectively. The optional defaults.py experiment sizes its table from the default worker count and exits above ten workers to cap resource use. They create only local synthetic tables. Keep Python assertions enabled.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install duckdb==2.0.1
python correctness.py ./stock ./patched
python defaults.py ./stock ./patched
python measure.py measurement.csv
python disk.py ./stock ./patched
```

This appendix covers v2.0.1. See [verification on the main snapshot](../Verification.md) for the additional builds and tests.
