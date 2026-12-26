# Additional local checks on the guarded main build

All runs used [0a7e8df597](https://github.com/duckdb/duckdb/tree/0a7e8df597f639b8e9d582962b9ae329a76e38e9) with the [local change](duckdb-30652.patch) on macOS arm64. These are separate runs with some overlap. They do not cover the full DuckDB test suite or fork CI.

| Checks | Result | Capture |
|---|---|---|
| 485 optimiser and 41 ordering files, including the new regression | 526 passed, one partially skipped | [Runner output](results/main-optimizer-and-order.txt) |
| Partitioned execution, including the 10-million-row fixture | 1 passed | [Runner output](results/main-partitioned-slow.txt) |
| DuckDB smoke list | 250 passed | [Runner output](results/main-smoke.txt) |
| New test with statistics verification, forced external execution, restart after each statement, compressed in-memory storage, latest storage and 16 KiB blocks | 6 runs passed | [Runner output](results/main-extra-configs.txt) |

The partial skip comes from DuckDB's existing [partial aggregate precomputation test](https://github.com/duckdb/duckdb/blob/0a7e8df597f639b8e9d582962b9ae329a76e38e9/test/optimizer/partial_aggregate_precomputation.test#L50-L58). It leaves out checks for an optimisation disabled due to row group reordering. The new regression ran in full.

The initial smoke run passed 249 of 250 tests. The extension-loading test could not find the C++ demo extension in the local build. After building the demo targets we reran the full smoke list with no changes to the patch or tests. All 250 passed.

## Reproduce

First follow [the main build and patch steps](Verification.md#build-the-main-snapshot). Run the slow partitioning test on that build. Then enable the default extensions, TPC-H and TPC-DS, build the test bundles and demos, and run the additional checks. Start in the same directory as the main build instructions.

```sh
(cd main && ../build/test/unittest --workers 1 --batch-timeout 1800 test/optimizer/partitioned_execution.test_slow)
rev=0a7e8df597f639b8e9d582962b9ae329a76e38e9
DUCKDB_COMMIT="$rev" cmake -S main -B build -USKIP_EXTENSIONS \
  '-DBUILD_EXTENSIONS=tpch;tpcds' -DLINK_CORE_EXTENSIONS=ON
cmake --build build -j 6 --target shell test_loadable_extension duckdb_tests_loadable_extension \
  cpp_api_demo_loadable_extension cpp_api_demo_fail_loadable_extension cpp_api_demo_oom_loadable_extension
(
  set -e
  cd main
  ../build/test/unittest --workers 2 --batch-size 10 --batch-timeout 1200 \
    'test/optimizer/*.test' 'test/sql/order/*.test'
  ../build/test/unittest --workers 2 --batch-size 10 --batch-timeout 300 --test-list test/smoke_tests.list
  for config in verify_stats force_external force_storage_restart compressed_in_memory latest_storage block_size_16kB; do
    ../build/test/unittest --workers 1 --batch-timeout 600 --test-config "test/configs/$config.json" \
      test/optimizer/partitioned_execution_prefix_order.test
  done
)
```

## Shared helper controls

The partitioning logic also handles GROUP BY and window functions. We checked them separately using [group-window.sql](group-window.sql) with one worker and no disabled optimisers, on the original paired CLI builds from [Verification](Verification.md).

We grouped IDs into blocks of eight. The last block contains seven identical strings and one smaller string. The expected 614,401 groups covered all 4,915,200 rows. All group sizes and every row number within each window matched the independent formulas in the script. The plans show a single aggregate and a split window. This is evidence for these two controls only.

| Revision | Stock | With the guard |
|---|---|---|
| v2.0.1 | [Rows and plans](results/release-stock-group-window.txt) | [Rows and plans](results/release-guard-group-window.txt) |
| Main snapshot | [Rows and plans](results/main-stock-group-window.txt) | [Rows and plans](results/main-guard-group-window.txt) |

```sh
for exe in stock guard; do
  "./$exe" -batch -bail -noheader -csv :memory: < group-window.sql
done
```
