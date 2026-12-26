# DuckDB #30652 • Equal prefixes and out-of-order rows

Independent tests for [9iang22’s report](https://github.com/duckdb/duckdb/issues/30652) on macOS arm64, 26 December 2026. The proposed source change is local and experimental. Assisted by OpenAI Codex with reproduction, implementation and verification.

## What changed

The optimiser can ignore a leading sort key if that key is constant across all rows. In this example it sees matching 12-byte statistics for different 16-byte strings. It ignores the leading key when choosing partitions and splits the work on the second key. Each partition sorts correctly internally. Putting those partitions together leaves the smallest record at position 3,932,160 in the shared-prefix control (zero-based).

[PartitionedExecutionMinMaxEqual](https://github.com/duckdb/duckdb/blob/v2.0.1/src/optimizer/partitioned_execution.cpp#L183-L201) now requires both string endpoints to carry EXACT_STATS before equality can prove constancy. This uses the existing exactness metadata, following [constant propagation](https://github.com/duckdb/duckdb/blob/v2.0.1/src/optimizer/statistics/expression/propagate_function.cpp#L78-L83). The five inserted lines leave numeric comparisons and string range handling unchanged.

## What passed

| Case | Stock v2.0.1 | With candidate |
|---|---|---|
| Reporter’s five-million-row query, first key suffix | 0001067841 | 0000000001 |
| Two consecutive one-row pages, all optimisers enabled | IDs 33544 and 33546 | IDs 33544 and 33545 |
| Shared 12-byte prefix | 3,932,161 misplaced | 0 misplaced |
| Shared 11-byte prefix | 0 misplaced | 0 misplaced |
| Exact 12-byte string and longer extension | 3,932,161 misplaced | 0 misplaced |
| Shared 12-byte UTF-8 prefix | 3,932,161 misplaced | 0 misplaced |

Each full-order comparison checked every position in 4,792,321 returned integer IDs against a direct formula. Only the last inserted row sorts ahead of all other rows. In the shared-prefix case the original plan begins with row ID 0 and places the last inserted row at zero-based position 3,932,160. The incorrect ordering can make successive LIMIT/OFFSET queries skip a record. No data was deleted.

The new DuckDB SQLLogicTest failed on stock and passed with the guard (7 assertions). The existing partitioned_execution_coverage.test also passed (36 assertions). Local build flags favour correctness testing. The builds were used for correctness checks. The separate timing experiments compared plan choices on the release wheel. No direct patch speed benchmark, full upstream suite or fork CI was run.

## Trade-off

For a genuinely constant 16-byte string, the candidate can lose the split plan because the stored prefixes alone cannot prove equality. The control queries in controls.sql disable compressed materialization to expose the statistics check. Both binaries still split on the second key with exact five-byte and twelve-byte constants and a numeric constant. Only the 16-byte case lost its split. The all-optimisers-enabled cases in compare.py have their own plan results.

## Reproduce

For the small demonstration, run reproduce.sql using an in-memory DuckDB v2.0.1 session. To rebuild locally use a fresh source tree, a C++ compiler, CMake, Ninja and Python 3. Start in a fresh copy of this v2.0.1 directory outside any Git worktree. The source revision is 8d78114e90a53823803660bf821f6073ac87da8c. The release source archive lacks Git metadata, so the local build uses a version override.

```sh
curl -fsSL https://codeload.github.com/duckdb/duckdb/tar.gz/refs/tags/v2.0.1 -o duckdb-v2.0.1.tar.gz
tar -xzf duckdb-v2.0.1.tar.gz
cp partitioned_execution_truncated_keys.test duckdb-2.0.1/test/optimizer/
cmake -S duckdb-2.0.1 -B build -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_CXX_FLAGS_MINSIZEREL='-O0 -DNDEBUG' -DCMAKE_C_FLAGS_MINSIZEREL='-O1 -DNDEBUG' \
  -DOVERRIDE_GIT_DESCRIBE=v2.0.1-0-g8d78114e90 -DBUILD_UNITTESTS=ON -DBUILD_SHELL=ON \
  '-DSKIP_EXTENSIONS=icu;parquet;json'
cmake --build build -j 6 --target shell unittest
cp build/duckdb stock
(cd duckdb-2.0.1 && ../build/test/unittest test/optimizer/partitioned_execution_truncated_keys.test)
```

That last test is expected to fail on stock. Apply only in the fresh source directory.

```sh
(cd duckdb-2.0.1 && git apply ../duckdb-30652.patch)
cmake --build build -j 6 --target shell unittest
cp build/duckdb patched
(cd duckdb-2.0.1 && ../build/test/unittest test/optimizer/partitioned_execution_truncated_keys.test)
(cd duckdb-2.0.1 && ../build/test/unittest test/optimizer/partitioned_execution_coverage.test)
for exe in stock patched; do
  python3 compare.py "./$exe"
  "./$exe" -batch -noheader -bail -csv :memory: < controls.sql
done
```

The source patch also passes git apply --check against main at 0a7e8df597f639b8e9d582962b9ae329a76e38e9. This appendix covers v2.0.1. See the [additional results on main](../Verification.md). The results directory contains both CLI outputs, plans and focused test logs with the local compilation path removed.
