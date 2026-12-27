# Can we reproduce the wrong BF16 words outside PyTorch?

[PyTorch #210684](https://github.com/pytorch/pytorch/issues/210684) · [M4 Pro width results](WIDTHS.md) · [M5 reference report](m5-metal.txt)

**[Download metal_probe.py](https://raw.githubusercontent.com/JustAnotherShawn/community-patches/main/pytorch/210684/metal_probe.py)** · [Inspect the source](metal_probe.py)

Save just that file in a writable folder. Open Terminal there, activate the same **unmodified** Python 3.12 environment used for the width test, and run once.

```sh
python3 metal_probe.py
```

**Please review and attach the single `metal-210684-*.txt` file it creates.** A partial report is useful too. No need to edit PyTorch, apply the workaround, run the older scripts or send a Terminal log.

The test targets Apple Silicon, macOS 26 or later and [torch 2.17.0.dev20261221 at 3b56baf](https://github.com/pytorch/pytorch/commit/3b56baf4372ea6e955b5fd98ab75a4f7b1e15117). It checks the installed template before starting. The native stage uses the Mac's existing clang++ and SDK to build a temporary helper. If those tools are unavailable, the PyTorch results are saved first.

All inputs are synthetic. The script makes no downloads, uploads or edits to the installed package. It keeps the captured shaders and helper in temporary storage. The report includes software versions, GPU model when available, source digests, pipeline properties, numeric results and short error codes. It omits file paths, environment contents and compiler logs.

## Why column 66 is useful

In [qwopqwop200’s M4 Pro comparison](https://github.com/pytorch/pytorch/issues/210684#issuecomment-8115298086), head 1, row 4, column 66 of plain96 came back as 0.00762939453125. Its BF16 word is **`0x3bfa`**. That is also the FP16 encoding of the reference rounded to half precision. We checked all 65,280 finite BF16 encodings. Converting any of them numerically to FP16 cannot produce that word.

The new `mix` control gives the two possible rounding orders different fingerprints. Q and K are zero, so attention gives an equal-weight mean. In head 0 at column 66, every four keys carry three copies of 255/256 and one copy of 1. Head 1 reverses those counts.

| Head | Exact mean | Correct BF16 | Direct FP16 | BF16 rounded first, then converted to FP16 |
| ---: | ---: | --- | --- | --- |
| 0 | 1021/1024 | `0x3f7f` | `0x3bfa` | `0x3bf8` |
| 1 | 1023/1024 | `0x3f80` | `0x3bfe` | `0x3c00` |

The all-ones and column-tag controls can identify FP16-looking words, but both rounding orders give the same FP16 answer there. The fourth control, `cancel`, repeats 1, 2⁻¹², −1 and 0. Its exact mean is 2⁻¹⁴. For causal `mix` and `cancel`, only complete groups of four contribute to accuracy counts. The repeat comparison covers all rows.

## What runs automatically

| Path | Checks | What changes |
| --- | ---: | --- |
| Inductor | 136 | Stock compiled FlexAttention across [34 shapes](WIDTHS.md#prior-wider-check), four controls per shape. The script records the emitted shader before trying variants. |
| Direct MPS | 412 | Replays each captured shader with `torch.mps.compile_shader` and compares division with [qwopqwop200’s reciprocal workaround](https://github.com/pytorch/pytorch/issues/210684#issuecomment-8116591077) in memory. |
| Native Metal | 140 | Replays the five original shapes in a fresh process using Metal buffers and dispatch directly. Uses captured source and installed header text without importing the PyTorch runtime. |

Every check runs twice. The five original shapes also get the following tests.

- The original MPS and Metal shaders run with eight extra words between V rows, output rows, or both. Only the strides and buffers change. Output padding is checked for writes.
- Both paths try removing the PyTorch include and reducing the shader to an equal-weight mean without the matrix products or softmax.
- MPS also tries FP32 output and explicit integer rounding to BF16 for these finite inputs. These are diagnostic variants.

## How we’ll use the result

First check whether stock Inductor reproduces the M4 Pro error in this run. If it does, the same wrong words in direct Metal would give us a path to an Apple reproducer. If the reduced mean still fails, we can leave attention out of that reproducer. If only Inductor fails, we’ll compare its launch and buffer handling with the direct runs. If the reciprocal works across the sweep, those cases can become regression tests for a PyTorch change.

A word match identifies a bit pattern. Changing an expression, a header or the output type can also change how the compiler builds the rest of the program. These comparisons alone cannot identify the faulty instruction or separate the effects of GPU generation and macOS version.

## M5 reference

[Full report](m5-metal.txt) · Apple M5 · macOS 27.0 (26A428) · Python 3.12.16 · same pinned nightly

All 688 checks completed twice. **0 of 6,123,008 scored positions differed** on the first pass, including 159,232 FP32 positions. No words changed on repeat, and the output sentinel and padding checks found no problems. The native helper used Metal 4.0 with safe math and precise floating-point functions.

For anyone inspecting a saved report, `python3 metal_probe.py --verify m5-metal.txt` recomputes its summary without a GPU. `complete` describes coverage. Check `wrong`, `changes`, `padding` and `unwritten` under each path for correctness. Each `test` lists Q/K width, V width, causal flag, path, variant, control, V row stride and output row stride. `columns` counts mismatches by word type. `first` samples the head, row, column, actual word, expected word and, for 16-bit outputs, both FP16 alternatives. All positions are zero-based.

Assisted by OpenAI Codex
