# CPU Flash Attention across thread counts

[sofianelounici](https://github.com/sofianelounici) reported different text at 4 and 8 threads on Ryzen/Linux in [llama.cpp #35693](https://github.com/ggml-org/llama.cpp/issues/35693). Their [original patch](https://github.com/sofianelounici/blog-experiments/blob/df60cf3bc3a88c148da8458ef23b1a74642ff636/thread-count-llama-cpp/patches/fixed-kv-chunk.patch) introduced fixed 256-row slices and an ordered merge. This experiment builds on that approach and adds a way to see differences before the text changes.

**On an Apple M5 the first score difference appeared at step 213.** All 700 sampled tokens still matched. With fixed slices, the full rows of scores (logits) matched too. Ryzen/Linux still needs testing with this version.

## What changed

The [original CPU code](https://github.com/ggml-org/llama.cpp/blob/7a4bee930df5bf4dac5b7370196a4ce458fef5de/ggml/src/ggml-cpu/ops.cpp#L9628-L9631) divides the key/value cache by worker count. At 512 padded rows, four workers get 128 rows each and eight get 64. Changing the grouping can change floating-point rounding. Greedy decoding picks the highest score, so different scores can still produce the same token.

- [0001-fixed-kv-stream.patch](0001-fixed-kv-stream.patch) includes the reporter’s fixed grouping. Set `GGML_FA_FIXED_KV_CHUNK=256` before launch. With 512 rows both runs now merge two 256-row groups in the same order. Planning and execution read the same setting. The portable path reserves space for each head’s partial results. At 4,096 rows with 16 query heads, width 128 and 8 workers, the partials alone grow from 65 KiB to 130 KiB.
- On eligible Apple ARM64 builds, the same switch also enables a paired kernel for single-token decode with 16 query heads, 8 KV heads, width 128 and FP16 KV. One worker processes both queries sharing a KV head, reusing each load. It reads 64 rows at a time and merges at the original 256-row boundaries. **Ryzen uses the portable fixed-group path.**
- [0002-head-major-kv.patch](0002-head-major-kv.patch) is an optional layout experiment. It stores successive rows of each head 256 bytes apart instead of 2,048, with the same total KV payload. Set `LLAMA_M5_KV_HEAD_MAJOR=1` to opt in. It targets single-sequence Qwen3 with 8 KV heads of width 128, untransposed FP16 KV and CPU buffers. Context shifting is disabled for this layout. Saving and loading state requires repacking. Avoid mixed offload and device snapshots.
- [trace.patch](trace.patch) adds an optional diagnostic to `llama-completion`. [replay.py](replay.py) records the logits just before sampling, compares the raw rows while the input histories agree and stops comparing at the first token split. Skip both files for normal inference.

Both experiments default to off. Unset both variables to use the stock path. The 512-row condition uses the padded KV dimension, so the split path can already be eligible at 257 live tokens in this setup. The first observed difference was one token later, at 258 tokens in context.

## Replay the issue

Start in this folder with Git, CMake, a C++ compiler and Python 3.8+. Use a clean checkout of [7a4bee9](https://github.com/ggml-org/llama.cpp/commit/7a4bee930df5bf4dac5b7370196a4ce458fef5de). Patch 0001 already includes the fixed grouping, so apply it directly to that revision.

```sh
patches="$PWD"
work=$(mktemp -d)
git -C "$work" init -q
git -C "$work" fetch --depth=1 https://github.com/ggml-org/llama.cpp.git 7a4bee930df5bf4dac5b7370196a4ce458fef5de
git -C "$work" checkout --detach FETCH_HEAD
cd "$work"
git apply --check "$patches"/*.patch
git apply "$patches"/*.patch
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DGGML_NATIVE=ON \
  -DGGML_METAL=OFF -DGGML_BLAS=OFF -DGGML_ACCELERATE=OFF -DGGML_OPENMP=OFF \
  -DLLAMA_BUILD_SERVER=OFF -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_TESTS=OFF \
  -DLLAMA_OPENSSL=OFF
cmake --build build --target llama-completion --parallel 4
```

Set `model` to your local [Qwen3-1.7B-Q8_0.gguf](https://huggingface.co/Qwen/Qwen3-1.7B-GGUF/blob/90862c4b9d2787eaed51d12237eafdfe7c5f6077/Qwen3-1.7B-Q8_0.gguf). The file used here had SHA-256 `061b54daade076b5d3362dac252678d17da8c68f07560be70818cace6590cb1a`.

```sh
model=/path/to/Qwen3-1.7B-Q8_0.gguf
python3 "$patches/replay.py" build/bin/llama-completion "$model" stock
python3 "$patches/replay.py" build/bin/llama-completion "$model" fixed
```

Run each command separately. Exit 0 means both complete runs matched, 1 means a difference was found (expected for the M5 baseline), and 2 indicates a failed or incomplete replay. Each pair uses about 812 MiB of temporary disk space. The script removes traces on exit. Tracing adds I/O, so use a separate run for timing.

The script uses the issue’s train prompt, CPU only, a 4,096-token context, greedy sampling, seed 1 and 700 steps. Use `off` for the Flash Attention control, `planes` for fixed grouping plus the optional layout or append `--threads 4 6` to compare another pair.

## Results on one M5

| Run | Threads | Differing logit rows | First differing token |
| --- | --- | --- | --- |
| Stock Flash Attention | 4 vs 8 | 488 / 700 | None |
| Flash Attention off | 4 vs 8 | 0 / 700 | None |
| Reporter’s original patch at 256 | 4 vs 8 | 0 / 700 | None |
| Portable path with the Apple kernel compiled out | 4 vs 8 | 0 / 700 | None |
| Paired streaming at 256 | 4, 6, 8 | 0 / 700 | None |
| Paired streaming plus head-major KV | 4 vs 8 | 0 / 700 | None |

These comparisons are **within each row**. Changing the algorithm can change the output. The original patch was tested separately on the same revision. To repeat that control, use a fresh checkout with only the [original patch](https://github.com/sofianelounici/blog-experiments/blob/df60cf3bc3a88c148da8458ef23b1a74642ff636/thread-count-llama-cpp/patches/fixed-kv-chunk.patch) and `trace.patch`, then run `fixed`.

The paired runs matched its complete trace, including the sampled token IDs. This is one prompt, model and CPU build. It does not establish cross-platform equivalence or a general speedup.

For a Ryzen comparison, the first differing logit step and first differing token in `stock` and `fixed` would be especially useful. There is no need to upload the raw traces.

[MIT license and upstream notices](LICENSE) · [llama.cpp](https://github.com/ggml-org/llama.cpp) · [Original experiment](https://github.com/sofianelounici/blog-experiments/tree/df60cf3bc3a88c148da8458ef23b1a74642ff636/thread-count-llama-cpp)
