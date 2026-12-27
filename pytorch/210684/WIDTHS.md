# Do the affected columns move with V?

[PyTorch #210684](https://github.com/pytorch/pytorch/issues/210684) · [M4 Pro before and after](https://github.com/pytorch/pytorch/issues/210684#issuecomment-8116591077) · [Width check](width_words.py)

**[Current one-command check](METAL.md)** · [M4 Pro results from qwopqwop200](https://github.com/pytorch/pytorch/issues/210684#issuecomment-8117262831)

## M4 Pro results

Our three-column prediction held at width 80. Width 88 came back clean, and width 96 exposed a wider band that changed with the mask. In all four failing shapes, the first affected column was V width minus 32. That observation alone cannot predict which widths will fail.

| Q and K | V | Mask | Wrong columns, zero-based | Wrong words per control |
| ---: | ---: | --- | --- | ---: |
| 80 | 80 | Causal | 48–50 | 384 |
| 96 | 80 | Causal | 48–50 | 384 |
| 96 | 88 | Causal | None | 0 |
| 96 | 96 | Plain | 64–72 | 1,152 |
| 96 | 96 | Causal | 64–67 and 70–72 | 896 |

The reporter used the unmodified nightly on an M4 Pro with macOS 27.2 (26B123). The ones and column-tag controls agreed on every affected column. All 128 head-row positions in each listed column carried the corresponding FP16 word. No values changed on repeat. All five generated shader source hashes matched the M5 run.

[Earlier tests at causal width 80](https://github.com/pytorch/pytorch/issues/210684#issuecomment-8116591077) found 384 wrong words per control with division and zero after the reporter’s reciprocal change. The five-shape table above uses division throughout.

## M5 results

[Raw JSON lines](m5-widths.jsonl) · [Checked summary](m5-summary.txt)

Apple M5, macOS 27.0, torch 2.17.0.dev20261221 at 3b56baf4372ea6e955b5fd98ab75a4f7b1e15117. All 34 shapes compiled with the original division expression. There were 17 causal and 17 plain shapes, using 30 matrix kernels and four non-matrix kernels. All 69 controls agreed exactly with their expected BF16 words. Of 808,960 words on the first pass, zero differed. Zero changed on repeat.

We verified all 34 generated source hashes against the local compiler output. With Q/K fixed at 128, all nine widths used identical shader source except for the D_V constant within each mask setting. The generated sources for 80/80 causal and 96/96 plain matched those from the earlier random cases. With Q/K fixed at 96, the width-88 SHA-256 prefixes matched the two predictions in our [pre-run notes](NOTES.md) for both masks.

This M5 produced no wrong words to locate. Source hashes identify text supplied for compilation and do not establish identical machine code.

## Original five-shape predictions

The initial prediction was that the last dimension of V selected three columns at offsets −32, −31 and −30. The table below preserves the predictions we made before seeing the M4 Pro results. The original [width_words.py](width_words.py) command was

```sh
python3 width_words.py > widths-stock.jsonl
```

| Mask | Q and K | V | Prediction if the full pattern repeats | Purpose |
| --- | ---: | ---: | --- | --- |
| Causal | 80 | 80 | 48, 49, 50 | Confirm the original failure on this run |
| Plain | 96 | 96 | 64, 65, 66 | Map the random example with an exact control |
| Causal | 96 | 80 | 48, 49, 50 | Change Q and K while holding V at 80 |
| Causal | 96 | 88 | 56, 57, 58 | Test a new width between the two original cases |
| Causal | 96 | 96 | 64, 65, 66 | Hold Q, K and mask fixed across the last three rows |

The M4 Pro results above come from the `columns` and `repeat_changes` fields. The separate [summary reader](verify_widths.py) is optional. Run it in the same directory as width_words.py using `python3 verify_widths.py widths-stock.jsonl`. No model or external data is needed. The script sets TORCHINDUCTOR_FORCE_DISABLE_CACHES for its own process, resets the compiler between shapes, and requests static full graphs. The test uses an internal PyTorch compiler function from the pinned nightly to record shader source hashes and kernel constants. Other versions may differ. It forwards the original source and returns the unmodified library. There are no edits to the installed package.

## Reading the result

- Each input uses one batch, two heads and 64 positions. Q and K are zero. For every nonempty row all allowed keys have equal scores. V is constant along the key axis. Its known value is the reference, independent of eager attention.
- The first control is all ones. In the second, column c contains exactly 1 + c/128. Each of the first 128 columns has a unique BF16 word (0x3f80 + c) and a unique FP16 word (0x3c00 + 8c). The two formats always differ for the same column. Above width 112, a word can also match a different column in the other format. For example, FP16 column 112 and BF16 column 0 both use 0x3f80. The original width-80 ramp is included as a third control at the original causal shape. All controls run twice.
- `columns` maps each differing column to [wrong words, exact FP16 hits]. `row0` lists differing columns separately for the first query of each head. `first_hit` gives [head, row, column, actual, expected BF16, expected FP16]. `other_sources` identifies alternative value columns when the original tags are unique. For ambiguous alternatives it lists the BF16 match first and omits the FP16 alternative. Treat it as a clue only. The labels describe the first pass. If `repeat_changes` is nonzero, see `repeat` for the second pass.
- `exact_band` requires all 384 matching FP16 words on the predicted columns and no other mismatches. `clean` means all values matched the BF16 reference. `other` covers partial bands, shifted columns, different formats and other discrepancies. A clean width rules out an unconditional failure at every width on that setup. An error outside the predicted band challenges the location rule even when the fault does occur.
- The original causal 80/80 control established that this run reproduced the M4 Pro failure. A clean M5 or a run using the workaround cannot establish where a failing M4 Pro will put the bad words.
- A matching pattern tells us which words are visible to the caller. It cannot tell us where in the Metal toolchain they were produced. A changed expression may also change code generation elsewhere.

## Prior wider check

`python3 width_words.py --full` runs 34 shapes. It includes the five above and both mask settings with Q/K fixed at 128 and V varying from 64 to 128 in steps of eight. In the pinned template this keeps the matrix kernel, 32×32 tile, shared KV width and scale fixed. Accumulator length, V loads, strides and output code can still vary. The Q/K=95 controls use a different kernel path and are separate comparisons. `python3 width_words.py --self-test` tests only the classifier against constructed words, with no GPU or PyTorch requirement.

Assisted by OpenAI Codex
