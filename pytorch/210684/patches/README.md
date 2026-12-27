# PyTorch #210684 · Preserve BF16 division with a known output stride

Thanks to [qwopqwop200](https://github.com/pytorch/pytorch/issues/210684) for reporting this, proposing the reciprocal and running [all 688 checks on an M4 Pro](https://github.com/pytorch/pytorch/issues/210684#issuecomment-8118660492). The two Macs used the same 142 shader sources. The M4 Pro produced 130,240 wrong words across 224 tests. The M5 produced zero across the same 6,123,008 scored positions.

**[Proposed stride patch](known-stride.patch)** · [Stock vs patched test](check_stride.py) · [All predictions and observations](comparison.csv) · [Reporter’s workaround](reciprocal.patch)

Our patch tells Metal when adjacent output columns are exactly one element apart. It changes only how the shader calculates the write address and leaves the division intact. On our M5 it matched stock on 3,660,800 random outputs. **The stride patch still needs an affected M4 Pro run.** The original 688 checks predate this patch.

For a workaround already demonstrated on the M4 Pro, qwopqwop200’s reciprocal produced zero errors on the controls. We included a separate BF16-only implementation that generates the exact shader text used in those replays. Try the patches independently.

## What the M4 Pro confirmed

We used the [first five shapes](../WIDTHS.md) to identify a pattern in the output loop after offline compilation for the M4 target. Before seeing the wider report we saved a [prediction file](predictions.json) locally. We are publishing it here alongside the comparison. The file hash identifies the contents. It does not independently establish when we made the predictions.

**All 29 new shapes matched**, including 23 clean cases and every affected column in the other six. The forecasts were for the original all-ones and column-tag controls. Both Inductor and direct MPS agreed. Columns are zero-based.

| New D_QK | D_V | Mask | Predicted columns | Observed columns |
| --- | --- | --- | --- | --- |
| 64, 128 | 80 | Causal | 48–50 | 48–50 |
| 80, 128 | 96 | Plain and causal | 64–72 | 64–72 |
| Remaining 23 configurations | Various | Both represented | None | None |

That gives 2 × 3 + 4 × 9 = **42 affected shape–column pairs**. Width 88 stayed clean. The five calibration shapes include the exception at causal (96,96), where columns 68 and 69 were clean. [Every shape, including the clean ones](comparison.csv).

For the offline comparison we compiled the original Metal 4.0 sources with safe math and precise functions using toolchain 32023.928. We compared the files for targets g16s and g17g and ordered two recurring byte patterns by their position in the executable text. The ordinal positions of the alternate pattern on g16s gave the predicted columns. The [method and limits](METHOD.md) matter here. A change in surrounding code can move these positions. We have no instruction-level diagnosis.

## Why rounding alone doesn't explain it

All 130,240 wrong words matched the FP16 representation of the expected answer. Only the [mixed-value control](../METAL.md#why-column-66-is-useful) separates direct FP16 rounding from converting an already rounded BF16 result to FP16. **All 23,392 of its wrong words matched direct FP16**, and none could come from numerically converting a rounded BF16 to FP16. For example, at column 66 the first head gave `0x3bfa` where BF16 would be `0x3f7f` and BF16 followed by FP16 would be `0x3bf8`.

| M4 Pro path | Wrong / scored | Shapes |
| --- | ---: | ---: |
| Stock Inductor | 25,664 / 1,297,920 | 34 |
| Direct MPS, original including padding tests | 51,968 / 1,775,616 | 34 |
| Native Metal, original including padding tests | 35,072 / 636,928 | 5 |
| Native Metal, PyTorch headers removed | 8,768 / 159,232 | 5 |
| Direct MPS, reciprocal | **0 / 1,297,920** | 34 |
| Native Metal, reciprocal | **0 / 159,232** | 5 |

These are selected rows of the [full M4 Pro report](https://gist.github.com/qwopqwop200/5c770ce92fb2b5cdda1f580356dfb2e6). The 140 native checks agreed with their matched MPS checks on recorded counts, columns and samples. Repeats were stable, every output slot was written and padding stayed intact. The native run without PyTorch headers reproduces the issue outside the PyTorch runtime. The M4 Pro ran macOS 27.2, Metal 32023.922. The [M5](../m5-metal.txt) ran macOS 27.0. These runs cannot isolate the effects of GPU generation, OS and compiler version.

## Patch choices

- [known-stride.patch](known-stride.patch) uses the output layout already computed by [Inductor](https://github.com/pytorch/pytorch/blob/3b56baf4372ea6e955b5fd98ab75a4f7b1e15117/torch/_inductor/kernel/flex/common.py#L383-L409). When consecutive columns are one element apart, the BF16 matrix shader writes to `out_base + d`. It keeps the original division. All other layouts, dtypes and the fallback retain their original indexing. The alternate pattern disappeared from [30 matrix shaders on both offline targets](bench/stride-matrix.json). **No M4 Pro runtime result yet for this patch.**
- [reciprocal.patch](reciprocal.patch) implements the reporter’s change for BF16 in both forward templates. It computes the reciprocal after the existing zero guard. FP16 and FP32 retain division. Multiplication by a rounded reciprocal can change BF16 rounding near ties.

On the M5, across 35 [longer native Metal cases](bench/) and 3,660,800 random outputs per variant, the stride change matched stock bit for bit. The reciprocal differed in 22 positions. Those are differences from stock, not a count of incorrect results. Median GPU time changed by −2.00% and −0.98% respectively, with slowdowns in some shapes. No M4 speed claim.

Both patches applied separately and passed syntax checks on [3b56baf4](https://github.com/pytorch/pytorch/commit/3b56baf4372ea6e955b5fd98ab75a4f7b1e15117) and [46732ab0](https://github.com/pytorch/pytorch/commit/46732ab04d80d52c377974c6cdcfb906fb889a84). We checked 408 template cases per patch per revision using recorded score and mask expressions. The reports measure shader replays. Neither packaged patch has completed an end-to-end patched Inductor run on an affected Mac.

## Check either patch without changing the installed wheel

Use the unmodified Apple Silicon nightly torch 2.17.0.dev20261221 at 3b56baf4 in a Python 3.12 environment with Git. Download [check_stride.py](check_stride.py) and the desired patch into the same folder. Run one command there.

```sh
python3 check_stride.py
# Or, with reciprocal.patch instead
python3 check_stride.py --reciprocal
```

The script applies one patch to temporary copies of the two pinned modules and runs stock and patched Inductor in separate processes. It checks the emitted source and BF16 words for the five original shapes with both controls. A useful confirmation requires reproducing the original wrong columns and then seeing zero mismatches, including on width 88. A clean stock run cannot confirm a fix. We verified the launcher's `--offline` mode for each patch, which checks file hashes, patch application and Python syntax only. The new launcher still needs live GPU validation.

For a source build, from a clean checkout at either revision use `git apply --check /path/to/known-stride.patch` followed by `git apply /path/to/known-stride.patch`, or substitute the other patch. The original [metal_probe.py](../metal_probe.py) deliberately checks stock source hashes. Use it only with the unmodified wheel.

[Reproduce the data comparison without a GPU](METHOD.md) · [Original thread](https://github.com/pytorch/pytorch/issues/210684)

Assisted by OpenAI Codex
