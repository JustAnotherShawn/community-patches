# Reproduce the clock and typed-offset checks

Use a fresh local working directory with a fully patched DataFusion checkout named `upstream`. Copy this folder’s `runner` next to that checkout. The small Rust programs use DataFusion in the adjacent checkout. The remaining checks use Python 3.12 and its standard library. Use absolute scratch paths and keep Python assertions enabled. The dependency cache must contain the locked crates for offline builds. If needed, run `cargo fetch --locked --manifest-path "$scratch/runner/Cargo.toml"` after copying the runner and before building it. The zone check also reads the extracted chrono-tz 0.10.4 sources under Cargo's registry.

From this probes directory, with `scratch` set to that working directory, run the following commands.

```bash
set -euo pipefail
cp -R runner "$scratch/runner"
cargo build --manifest-path "$scratch/runner/Cargo.toml" --offline --locked --bins --target-dir "$scratch/target"
python3.12 -B run.py "$scratch/target/debug" "$scratch/results"
```

The checker stops at the first failure. Use a new result directory for each run. To rerun just the Melbourne membership comparison, use `python3.12 -B mixed-wide.py "$scratch/target/debug/qcx" "$scratch/melbourne"`. The SQL files here use a line containing two semicolons between statements for the streaming driver. Its `@stream` directive registers sorted batches. The final column starting with an at sign records how many batches the stream had read.

The two mixed-offset examples test compatibility with stock. In the larger check each row contributes one distinct power of two. A wrong member changes the sum even if the total number of members stays the same. Exact integer nanosecond comparisons determine the expected members. The Melbourne offset rules in this small oracle apply only to the dates in this example.

To run the date, nested partition and 160 typed-offset checks as well, use the same build. Set `tools` to its binaries directory and `results` to a new output path. Run these from this probes directory.

```bash
set -euo pipefail
mkdir -p "$results/replay"
for case_name in far-dates far-dates-streaming split-partition; do
    "$tools/qcx" "$case_name.sql" 2 1 > "$results/replay/$case_name.log"
done
"$tools/apioff" > "$results/replay/typed.log"
python3.12 -B check-replay.py "$results"
```

## Check the subsequent frame repairs

With the same local `CARGO_HOME` containing chrono-tz 0.10.4, run the following command after building all binaries.

```bash
python3.12 -B limits.py "$scratch/target/debug" "$scratch/frame-results"
```

The zone checker reads the locked Rust table directly. It first confirms that weekly samples cover each zone’s offset extremes. It separately calculates expected members from the exact transitions, including the transitions for Moldova. Planner cutoff checks characterize a conservative envelope. They do not imply that every allowed pair of distances occurs at a particular instant. The additional diagnostic queries have no pass criterion.

The minimum-day and mixed-scale programs check typed API calls. The second duration pair deliberately mixes incompatible resolutions. Rejection is expected and a panic fails the test. The exponent cases compare decimal order using the digits and exponent without expanding powers of ten.
