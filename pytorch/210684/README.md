# PyTorch #210684 · Which attention result is closer?

**[Stride patch, the reporter’s reciprocal workaround and 29 new predictions](patches/)** · [M4 Pro report](https://github.com/pytorch/pytorch/issues/210684#issuecomment-8118660492) · [M5 report](m5-metal.txt)

Thanks to qwopqwop200 for running the [one-file Metal comparison](METAL.md). Outside the original five calibration cases, all six failing shapes, 23 clean shapes and 42 affected shape–column pairs matched our [saved predictions](patches/comparison.csv). Native Metal reproduced the failure even with the PyTorch headers removed.

The reporter’s reciprocal workaround passed every replay control. Our separate [stride patch](patches/known-stride.patch) retains division and needs an affected M4 Pro run. The earlier [width checks](WIDTHS.md) and original investigation follow.

## Original comparison

The [original cases and proposed reciprocal workaround](https://github.com/pytorch/pytorch/issues/210684) are from qwopqwop200. Our [initial check](compare.py) runs stock PyTorch. It compares eager and compiled output against a third calculation using the **same** BF16 inputs copied to the CPU and widened to FP64.

## Check the output bits on the affected Mac

[qwopqwop200's M4 Pro rerun](https://github.com/pytorch/pytorch/issues/210684#issuecomment-8115298086) matched all three M5 input fingerprints and eager-vs-FP64 maximum errors. At each case's largest compiled-vs-FP64 error, rounding the reference to FP16 and reading those bits as BF16 reproduces the reported compiled value exactly.

| Case | Head, row, column | Reference rounded to FP16 | FP16 bits | Reported compiled BF16 |
| --- | --- | ---: | --- | ---: |
| plain96 | 1, 4, 66 | 0.9970703125 | `0x3bfa` | 0.00762939453125 |
| causal80 | 0, 4, 49 | −1.4453125 | `0xbdc8` | −0.09765625 |
| constant80 | 0, 52, 50 | 0.3125 | `0x3500` | 0.000000476837158203125 |

This appears selective. For example, causal80 column 51 on that same row has the expected BF16 rounding. These words are inferred from the reported values. The component responsible remains open.

Save [compare_words.py](compare_words.py) and run it by itself in the same PyTorch environment, first on stock and optionally again with the reciprocal workaround.

```sh
python3 compare_words.py
```

The script repeats the three original cases and adds `ones80` last. Both controls use zero Q and K and repeat V across keys. Every output should equal its corresponding V. For `ones80`, the expected BF16 word is `0x3f80` (1.0). The FP16 word for 1.0 is `0x3c00`, which reads as 0.0078125 in BF16.

The last two JSON lines include **`words` objects for `constant80` and `ones80`**. Each covers 10,240 compiled outputs. The script views their storage as 16-bit integers on the CPU. For each differing column it reports `[BF16 mismatches, exact FP16 matches among those mismatches]`, summed across both heads and all rows. An empty column map means all words matched the expected BF16 bits. The zero in the ramp has identical bits in both formats, which is one reason for adding the all-ones control.

## Original comparison on a Mac

Save [compare.py](compare.py) and run it in the environment where you saw the difference. You need a version of PyTorch with MPS, BF16 and compiled FlexAttention support. No model, external data or extra Python packages are needed. Our [M5 run](m5.json) includes the input fingerprints and signed values.

```sh
python3 compare.py
```

The script generates synthetic inputs locally and prints four lines of JSON. PyTorch may also show a warning that eager attention is unfused. To save just the JSON, redirect stdout to a new file.

1. The first line gives the software versions and settings. Please include the chip model separately.
2. The next two lines cover width 96 without a mask and width 80 with a causal mask. Both use batch 1, two heads and 64 positions. The script seeds once and runs the two cases in the order reported.
3. The last line is the constant-value control. Check `vs_exact_V`. Both implementations should be compared to the input value itself.

For a failing case, the most useful field is **`compiled_vs_eager`**. It gives the largest absolute gap and the signed eager, compiled and FP64 values at that same zero-based head, row and column. The other two maxima can occur at different positions. Compare `qkv_sha256` between machines before assuming the same seed gave identical inputs. It covers the contiguous BF16 bytes of Q, K and V in order.

## What we measured

PyTorch [2.17.0.dev20261221](https://github.com/pytorch/pytorch/commit/3b56baf4372ea6e955b5fd98ab75a4f7b1e15117), macOS 27.0, Apple M5, fast math and MPS fallback environment overrides unset. All figures are maximum absolute differences.

| Case | Original M4 Pro report, compiled vs eager | M5 compiled vs eager | M5 compiled vs FP64 | M5 eager vs FP64 |
| --- | ---: | ---: | ---: | ---: |
| Plain 96 | 0.9921875 | 0.00390625 | 0.00195006 | 0.00325303 |
| Causal 80 | 1.34375 | 0.0078125 | 0.00383749 | 0.00668826 |

For example, the largest gap in the causal case was at head 0, row 1, column 47. Eager returned 1.5625, compiled returned 1.5703125 and FP64 gave 1.56833190. Here the compiled answer was closer.

The M4 Pro used macOS 27.2. The M5 used macOS 27.0. This comparison changes both the chip and the OS, so it cannot distinguish the effect of either variable alone.

## A control with an exact answer

Set Q and K to zero and repeat the same value vector at every key. At row 59, causal attention sees 60 equal weights. Their mathematical sum is one, so the answer must be the original vector. The control varies the values across columns to make a misplaced column visible.

The [eager implementation](https://github.com/pytorch/pytorch/blob/3b56baf4372ea6e955b5fd98ab75a4f7b1e15117/torch/_higher_order_ops/flex_attention.py#L313-L326) converts softmax weights to the query dtype before multiplying by V. In BF16, rounding 1/60 gives 137/8192. Sixty such weights sum to 1.00341796875. At column 1, multiplying by −1.21875 and rounding to BF16 predicts −1.2265625, a difference of 0.0078125.

That prediction matched the signed outputs at head 0, row 59, column 1. Eager gave −1.2265625 and compiled gave −1.21875. Across the whole control the maximum absolute error against V was 0.0078125 for eager and zero for compiled.

This accounts for the small eager difference on the control. The larger compiled errors on the M4 Pro prompted the separate bit check above.

Assisted by OpenAI Codex
