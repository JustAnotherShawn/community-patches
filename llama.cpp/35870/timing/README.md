# Does padding split-KV partials help?

[Issue #35870](https://github.com/ggml-org/llama.cpp/issues/35870), item 3. For a head width of 128, each worker writes two floats and a 128-float vector. Adjacent results start **520 bytes apart**. Neighbours can share a boundary line. The kernel accumulates in local scratch and publishes a partial once per head and chunk.

## One Apple M5, CPU only

Each entry is the median change in graph completions per second, with the number of faster runs in parentheses. Each cell uses 18 paired trials. Positive means faster than packed.

| KV rows | 4 workers, 576 B | 4 workers, 640 B | 8 workers, 576 B | 8 workers, 640 B |
| --- | ---: | ---: | ---: | ---: |
| 256, control | +0.47% (11) | −0.08% (9) | +0.05% (9) | −0.22% (9) |
| 512 | −0.31% (8) | +0.21% (10) | +0.12% (9) | +0.48% (10) |
| 4,096 | −0.21% (8) | −0.46% (8) | +1.40% (10) | −0.28% (8) |
| 8,192 | −0.03% (9) | −0.83% (8) | −6.33% (8) | −2.77% (6) |

**No consistent gain emerged.** The middle 50% of paired changes spanned zero in every cell. For example, the −6.33% result ranged from −12.5% to +5.3% between its quartiles. At 256 rows the split path is inactive, so differences there illustrate timing noise. These wall times measure an isolated graph. They cannot establish cache coherence traffic or predict end-to-end generation speed on another CPU.

## Reproduce

From this directory, use Python 3.8+ to summarize [four-worker](fa-4.csv) and [eight-worker](fa-8.csv) measurements. For a fresh run on macOS or Linux, also install Git, CMake and a C++17 compiler. The second command fetches [b13368](https://github.com/ggml-org/llama.cpp/commit/7b923e60af99239b876f33c192b736623ab573cf) into a new temporary directory, builds stock and then the study variant, and checks each thread count against stock.

```sh
python3 summary.py
sh run.sh
```

[bench.cpp](bench.cpp) uses deterministic synthetic inputs shaped like one Qwen3-1.7B decode step, with 16 FP32 query heads, 8 FP16 KV heads, width 128 and all KV rows visible. It reuses one thread pool per process. Lengths ascend for four workers and descend for eight.

[stride.patch](stride.patch) is for this isolated test only. It changes the planner, writer and reducer together. A process-global selector is written between synchronous graph calls. The study uses a 128-byte-aligned workspace. CSV field `pad` selects 1, 64 or 128 bytes of alignment, giving strides of 520, 576 or 640 bytes. The packed baseline uses the same study binary. Keep this selector out of concurrent applications.

Each trial runs all three layouts. The six possible orders repeat three times. After three warmups per layout, `us` is the mean elapsed microseconds across `n` graph calls. No per-worker logging runs in this loop. Outputs are checked byte for byte before and after each timed block, within each thread count. [summary.py](summary.py) pairs by KV length and trial, then computes `100 × (packed_us / padded_us − 1)` before taking the median.
