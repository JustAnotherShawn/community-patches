# CPU worker replay and a cross-entropy fix

[KonstantinUsanov and the Gehtsoft team](https://github.com/ggml-org/llama.cpp/issues/35870) shared a [cache-line padding patch](https://github.com/user-attachments/files/36840871/false-sharing-fixes.patch) for [llama.cpp b13368](https://github.com/ggml-org/llama.cpp/commit/7b923e60af99239b876f33c192b736623ab573cf). Thank you for making the proposal testable.

**[V3 retest and 64 vs 128 byte measurements](v3/)** — The author fixed the overlap in v2 and restored the stock reduction in v3. V3 matched stock in the M5 checks, including the 128-worker case. The original replay and correction below cover v1 only.

## Original v1 investigation

**I’d leave cross-entropy unchanged for now.** Applying the attachment produced intermittent incorrect training losses on an Apple M5. The stock build passed. If keeping the padded subtotals, [fix-loss-layout.patch](fix-loss-layout.patch) is a small correction to apply **after** that exact attachment. It changes only the loss operation and its workspace reservation. There is no evidence here of an effect on generated text.

## See one failure

Download [worker-replay.html](worker-replay.html) with GitHub’s **Download raw file** button, then open it locally. Both captures are embedded. No network connection, model weights or installation are needed to view them.

1. Start with **Capture A → Submitted → 8 workers → Mismatch**. Select W2. It computed −38.81624 and its slot at byte 128 held zero after the graph returned. The loss was 4.24553 instead of 4.85203.
2. Press **Play** or step between events. Select **Match** to see the same overlap in a run where the values survived.
3. Choose **Corrected**. W0’s scratch now starts at byte 512, past all eight subtotal slots. Switch to **Capture B** for a different schedule.
4. Open **Flash Attention** to inspect each worker’s KV rows, writes for 16 query heads, time in the barrier and reduction. Change the modelled line width to explore boundary sharing.

The times are software timestamps around actual code. The view uses relative workspace offsets. It cannot identify the precise instant of an overwrite, physical cache transfers or which core ran a worker. Use the [separate measurements](timing/) for timing comparisons.

## Why the loss changes

In the attachment the scratch pointer advances by one padded stride, while subtotal addresses advance by that stride **per worker**. With eight threads and a 64-byte stride, W0 uses bytes 64–575 as scratch. W1 through W7 store four-byte subtotals at bytes 64, 128, 192, 256, 320, 384 and 448. These writes can race on the same bytes. False sharing alone would involve different bytes on one cache line. A barrier after the stores cannot recover earlier values.

The correction reserves one padded float slot per worker, then allocates scratch beyond the entire subtotal region. It gathers the subtotals in thread order and uses the original ggml summation and scaling operations. This also preserves the original reduction precision on the tested build.

## Evidence

[check.cpp](check.cpp) uses 64 examples with zero logits and one-hot labels. All 128 classes are equally probable. The expected mean loss is ln(128) ≈ 4.85203026. We counted nonfinite values and absolute errors over 0.00001. Each batch used 20 new processes with 32 evaluations per thread count, on macOS ARM64 with Apple Clang 21, CPU Release and OpenMP, BLAS, Accelerate and Metal off. No worker tracing ran during these checks.

| Incorrect losses | 1 thread | 4 threads | 8 threads |
| --- | ---: | ---: | ---: |
| Stock, all three batches | 0 / 1,920 | 0 / 1,920 | 0 / 1,920 |
| Attachment, first batch | 0 / 640 | 8 / 640 | 7 / 640 |
| Attachment, fresh checkout | 0 / 640 | 3 / 640 | 6 / 640 |
| Attachment, static verification build | 0 / 640 | 3 / 640 | 2 / 640 |
| Attachment plus correction, all three batches | 0 / 1,920 | 0 / 1,920 | 0 / 1,920 |

Across the 4- and 8-thread tests, the attachment returned **29 incorrect results in 3,840 evaluations**. Stock and corrected each returned **0 in 3,840**. Frequency depends on scheduling. The first two batches used shared libraries. The third used the static build in [capture/run.py](capture/run.py). Windows/MSVC remains untested here.

- [First batch and controls](evidence/uniform-trials.csv) and [two further batches](evidence/repeat.csv). Two controls each passed 1,920 evaluations. One reverted just the loss changes. The other reserved space for all subtotals and shifted scratch past them, keeping the submitted summation.
- [Nonuniform cases](evidence/nonuniform-summary.csv) cover five shapes with two nonzero target probabilities, four thread counts including 17, and eight repeats. Stock and corrected matched on 160/160 values at the same thread count. Maximum absolute error against a double-precision reference was about 1.1 × 10⁻⁶.

## The six proposals

| Item | Observation on this build | Suggested next step |
| --- | --- | --- |
| 1 · Thread pool | [Compiler layout](evidence/layout.csv) places stock `n_graph` at byte 128 and `stop` at 324. The attachment leaves `current_chunk` four bytes before `stop`. | Check MSVC offsets and write frequency before adding padding. |
| 2 · Worker state | `sizeof(ggml_compute_state)` stayed 544 bytes. Allocating 576 bytes per worker leaves typed `workers[j]` indexing at a 544-byte stride. Adjacent `pending` flags were already 544 bytes apart. | Leave allocation unchanged unless actual field placements justify a type or indexing change. |
| 3 · Attention | At width 128 each partial is (128 + 2) × 4 = **520 bytes**. Only neighbouring boundaries can share a 64-byte line. The kernel accumulates locally before writing a partial per head and chunk. | [Balanced timing tests](timing/) found no consistent gain from 576- or 640-byte strides on this M5. Benchmark separately on the target CPU. |
| 4 · COUNT_EQUAL | [288 checks per build](evidence/count-equal.csv) passed across four shapes. Each secondary worker publishes once per call. | Correctness passed for these cases. A speed benefit still needs measurement. |
| 5 · Cross-entropy | Subtotal and scratch bytes overlap in the attachment. | Revert this part or try the correction above. |
| 6 · Graph planning | Loss storage must reserve the entire subtotal region before scratch. | Keep reservation, scratch offset and writer stride consistent. |

[Boundary counts](evidence/boundary-model.csv) model aligned blocks. For 16 heads and 8 workers, 112 of 127 consecutive boundaries share a 64-byte block at a 520-byte stride. The count falls to zero at 576 bytes. This describes possible sharing, without measuring hardware traffic.

## Reproduce

Start in this folder with Python 3.9+, Git, CMake and a C++17 compiler. Use a new output directory for each run. Download the original attachment once. The script verifies its SHA-256 before applying it, fetches the pinned source into a temporary directory and builds stock, submitted and corrected versions in turn.

```sh
curl -fLsS https://github.com/user-attachments/files/36840871/false-sharing-fixes.patch -o submitted.patch
python3 capture/run.py verify submitted.patch verification
python3 capture/run.py trace submitted.patch recording
```

On Windows use `curl.exe` and `py -3` from a Visual Studio developer shell. Those commands are offered for independent verification. Only the macOS build was run here. If you already have b13368 locally, append `--source PATH_TO_LLAMA_CPP_REPO` to each Python command.

**Verify** runs [the uniform test](check.cpp) and [COUNT_EQUAL](count-equal.cpp) on each build, then compares [nonuniform losses](nonuniform.cpp) on stock and corrected. Inspect the failure counts in the terminal and the per-process files in the output directory. A passing run of the attachment is possible.

**Trace** produces `recording/workers.json`. Use **Open trace** in the viewer. The [instrumentation](capture/instrument.py) and [single-operation harness](capture/trace.cpp) are for these exact shapes only. The loss replay keeps the first passing and failing examples observed per build and thread count, up to 512 attempts. Attention keeps the median-duration run of nine after two warmups. Instrumentation alters scheduling, so these selected examples are excluded from the failure counts and performance data.

[Upstream MIT notice](LICENSE) · [Original issue and attachment](https://github.com/ggml-org/llama.cpp/issues/35870)
