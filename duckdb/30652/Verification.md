# Reproducing the comparison

Tests ran locally on macOS arm64 on 26 December 2026. All inputs are synthetic. The release is v2.0.1 (`8d78114e90`). The development snapshot is pinned below. CLI builds favour correctness testing. No fork CI, full upstream suite or other platform was tested.

[Additional local checks](Broader-tests.md) include the broad optimiser and ordering runs, the slow partitioned execution test, smoke tests, additional configurations and two controls for the shared helper.

## Results

| Check | Unmodified | With the change |
|---|---|---|
| Original five rows, smallest suffix first | Starts at 0001067841 | Starts at 0000000001 |
| One exception, adjacent offsets, optimisers enabled | 34404, 34406 | 34404, 34405 |
| Full order, 12 common bytes | 3,932,161 misplaced | 0 misplaced |
| Full order, 11 common bytes | 0 misplaced | 0 misplaced |
| Full order, exact 12-byte string and a longer extension | 3,932,161 misplaced | 0 misplaced |
| Full order, shared 12-byte UTF-8 prefix | 3,932,161 misplaced | 0 misplaced |
| Five size and worker-count cases with adjacent offsets | 2 correct pairs, 3 incorrect | 5 correct pairs |

Both revisions gave these results. Each full-order case checks all 4,792,321 IDs using the expected value `(position - 1) % row_count` at each zero-based position in Python. The adjacent-offset demonstration uses a separate 4,915,200-row fixture.

The new [regression test](partitioned_execution_prefix_order.test) failed at offset 34406 on stock main and passed on guarded main and guarded v2.0.1. The [earlier forced-sort test](v2.0.1/partitioned_execution_truncated_keys.test) failed on stock v2.0.1 and passed with the guard. On main the existing coverage, collated-filter and DML CTE tests passed with the guard. The format check for the two changed files passed locally with clang-format 18.1.8 and the version check disabled. The pinned 11.0.1 executable was incompatible with this Mac.

## Build the main snapshot

Start from a copy of this 30652 folder outside any Git worktree with Git, Ninja, CMake, Python 3 and a C++ compiler. Use a fresh build directory. The v2.0.1 recipe is [separate](v2.0.1/Build-and-regression.md). The main snapshot uses the test extension and links JSON for its test runner.

```sh
rev=0a7e8df597f639b8e9d582962b9ae329a76e38e9
curl -fsSL "https://codeload.github.com/duckdb/duckdb/tar.gz/$rev" -o main.tar.gz
mkdir main
tar -xzf main.tar.gz -C main --strip-components=1
cp partitioned_execution_prefix_order.test main/test/optimizer/
DUCKDB_COMMIT="$rev" cmake -S main -B build -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_CXX_FLAGS_MINSIZEREL='-O0 -DNDEBUG' -DCMAKE_C_FLAGS_MINSIZEREL='-O1 -DNDEBUG' \
  -DBUILD_UNITTESTS=ON -DBUILD_SHELL=ON '-DSKIP_EXTENSIONS=icu;parquet'
cmake --build build -j 6 --target shell test_loadable_extension
cp build/duckdb stock
(cd main && ../build/test/unittest test/optimizer/partitioned_execution_prefix_order.test)
```

The last command should report 34406 where 34405 was expected. Apply the experimental change only to the fresh local source copy.

```sh
(cd main && git apply --check ../duckdb-30652.patch && git apply ../duckdb-30652.patch)
cmake --build build -j 6 --target shell test_loadable_extension
cp build/duckdb guard
for name in prefix_order coverage collated_filter dml_cte; do
  (cd main && ../build/test/unittest "test/optimizer/partitioned_execution_${name}.test") || break
done
```

## Compare the binaries

The commands write into a new folder. Run the scripts with Python assertions enabled. The full-output comparisons may need a few GB of free memory.

```sh
mkdir rerun
for exe in stock guard; do
  "./$exe" -batch -bail -noheader -csv :memory: < single-exception.sql > "rerun/$exe-rows.txt"
  "./$exe" -batch -bail -noheader -csv :memory: < plan-check.sql > "rerun/$exe-plan.txt"
  "./$exe" -batch -bail -noheader -csv :memory: < v2.0.1/controls.sql > "rerun/$exe-constants.txt"
  python3 v2.0.1/compare.py "./$exe" > "rerun/$exe-full.txt"
done
cp v2.0.1/correctness.py rerun/
python3 rerun/correctness.py ./stock ./guard
```

[Results](results/) contains the CLI output, optimised plans, controls and test logs. The failure excerpt omits local paths and rerun commands. Release full-order captures are in [v2.0.1/results](v2.0.1/results/). Only the original five-row query and explicit controls change optimiser settings. The adjacent queries and all four full-order comparisons keep them enabled.
