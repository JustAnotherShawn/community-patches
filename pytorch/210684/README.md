# PyTorch #210684 · Which attention result is closer?

We couldn't reproduce the large M4 Pro differences on an **M5 running macOS 27.0**. A smaller difference turned up in a test with a known answer. The compiled kernel preserved a constant value exactly at BF16 precision. The eager calculation differed by one BF16 step.

Thanks to [qwopqwop200](https://github.com/pytorch/pytorch/issues/210684) for the two original cases and proposed reciprocal workaround. This independent check runs stock PyTorch. It compares eager and compiled output against a third calculation using the **same** BF16 inputs copied to the CPU and widened to FP64.

## Run on a Mac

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

| Case | Reported M4 Pro compiled vs eager | M5 compiled vs eager | M5 compiled vs FP64 | M5 eager vs FP64 |
| --- | ---: | ---: | ---: | ---: |
| Plain 96 | 0.9921875 | 0.00390625 | 0.00195006 | 0.00325303 |
| Causal 80 | 1.34375 | 0.0078125 | 0.00383749 | 0.00668826 |

For example, the largest gap in the causal case was at head 0, row 1, column 47. Eager returned 1.5625, compiled returned 1.5703125 and FP64 gave 1.56833190. Here the compiled answer was closer.

The M4 Pro report used macOS 27.2. Both chip and OS differ. The two M5 results cannot tell us which path produced the large discrepancy on the M4 Pro, or whether a compiler change is involved.

## A control with an exact answer

Set Q and K to zero and repeat the same value vector at every key. At row 59, causal attention sees 60 equal weights. Their mathematical sum is one, so the answer must be the original vector. The control varies the values across columns to make a misplaced column visible.

The [eager implementation](https://github.com/pytorch/pytorch/blob/3b56baf4372ea6e955b5fd98ab75a4f7b1e15117/torch/_higher_order_ops/flex_attention.py#L313-L326) converts softmax weights to the query dtype before multiplying by V. In BF16, rounding 1/60 gives 137/8192. Sixty such weights sum to 1.00341796875. At column 1, multiplying by −1.21875 and rounding to BF16 predicts −1.2265625, a difference of 0.0078125.

That prediction matched the signed outputs at head 0, row 59, column 1. Eager gave −1.2265625 and compiled gave −1.21875. Across the whole control the maximum absolute error against V was 0.0078125 for eager and zero for compiled.

This accounts for a small difference in the control. It leaves the much larger reported error open. An FP64 comparison at the failing M4 Pro coordinate would help isolate it.

Assisted by OpenAI Codex with test design, implementation, analysis and documentation.
