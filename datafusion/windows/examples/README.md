# Four small controls

Each case is a separate check against an answer that can be worked out by hand. [results.json](results.json) records both builds. The runner checks the candidate against those answers, so a stock failure is never the pass criterion.

| File | What to look for |
| --- | --- |
| [28099.sql](28099.sql) | The last five values in groups 1 and 2 have three copies of one value and two of another six units away. Both variances are `(3/5)(2/5)6² = 8.64`. Group 3 has variance 2. Group 4 has standard deviation 0. |
| [26222.sql](26222.sql) | Both checks should be true in each row. Infinity and NaN affect only active frames. At rows 4 and 7 the sums are 5 and 9, and the averages are 2.5 and 4.5. |
| [28063.sql](28063.sql) | At 30 the interval [20,30] contains tags 4 and 8. It sums to 12. Zero distance picks the peers, including the NULL group, so the counts are 2,2,1,1,1. |
| [26689.sql](26689.sql) | Two nested keys represent the same logical NULL values. Compare ranks, dense ranks and group counts with and without `PERCENT_RANK`. Rows 0 and 1 must both return (3,2,2). [split-partition.sql](../review/probes/split-partition.sql) independently checks partition continuity. |

The first three files are SQL. The fourth and the partition control use `qcx` directives to construct Arrow batches with different physical encodings of the same value. `@nested` creates the fixture and a line with two semicolons separates commands. We compare by row ID and omit plan labels and emission counters from the JSON.

## Prepare the runners

Start in `datafusion/windows` in this repository. Set `stock` and `candidate` to **different absolute scratch directories**, each containing an Apache DataFusion checkout named `upstream` at the [pinned commit](https://github.com/apache/datafusion/commit/85e8473299397884bec463222a8f6e30d8e7480b). Apply [the candidate](../#apply-the-patches) only in the latter. Use Python 3.12 with assertions enabled. The two builds share the runner source and use separate target directories. The stock runner has a separate lockfile because the aggregate crate gains a dependency in the candidate. Use a Rust toolchain compatible with the pinned DataFusion checkout. We used Rust 1.99.1 on macOS arm64.

```bash
set -euo pipefail
test "$stock" != "$candidate"
for scratch in "$stock" "$candidate"; do
    test -d "$scratch/upstream"
    test ! -e "$scratch/runner"
    cp -R review/probes/runner "$scratch/runner"
    if [ "$scratch" = "$stock" ]; then
        cp review/probes/stock.Cargo.lock "$scratch/runner/Cargo.lock"
    fi
    cargo build --locked --release --manifest-path "$scratch/runner/Cargo.toml" \
        --target-dir "$scratch/target" --bin qc --bin qcx
done
a="$stock/target/release"
b="$candidate/target/release"
python3.12 -B examples/check.py "$a/qc" "$a/qcx" "$b/qc" "$b/qcx"
python3.12 -B history/replay.py "$a/qc" "$b/qc"
```

To repeat the larger measurements, keep these scratch paths and run `workload.py` and `check-six.py` as described in the [measurement notes](../review/#what-this-costs-on-100000-rows). The [additional probes](../review/probes/) use a fresh scratch directory and the full set of runner binaries.
