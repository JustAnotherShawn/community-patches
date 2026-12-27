# Longer attention runs on the M5

[Patch choices and M4 Pro data](../README.md) · [Raw M5 timings](m5-long.txt) · [Summarize the data](analyse.py)

The five original combinations of Q/K width, V width and mask each ran at lengths 64, 127, 129, 256, 512 and 1,024 with two heads, plus length 512 with eight heads. The native Metal host used the same random BF16 inputs across variants. This measures the shader outside PyTorch. Each variant produced 3,660,800 random outputs and passed the column tags, causal first rows and repeat checks. Maximum absolute error across a 93,280-position CPU FP64 sample was at most 0.0078 for each variant.

| Variant | Outputs different from stock | Median GPU time change | Faster cases |
| --- | ---: | ---: | ---: |
| Known unit stride (unit) | 0 | −2.00% | 20/35 |
| Reporter’s reciprocal | 22 | −0.98% | 24/35 |
| Eight-way loop cap (limit8) | 0 | +4.77% | 5/35 |
| Runtime branch with capped fallback (guarded) | 0 | +5.32% | 6/35 |

GPU times are per-dispatch medians from ten balanced command buffers per variant and case, then the median of the 35 relative changes. For unit stride, changes ranged from about −16% to +9.5%. Plain width 96 was 5.04% slower at the median across seven sizes. The 22 reciprocal differences measure changed rounding relative to stock. They do not imply 22 corrupt outputs.

The direct unit-stride shader is valid only where adjacent columns are one element apart. Only the original, capped loop and guarded variants took the separate stride-two check with padding sentinels. The proposed patch keeps the original expression when unit spacing is unknown.

## Reproduce

With Python 3.12, run `python3 analyse.py` to check the stored M5 measurements. To regenerate the native benchmark, use a writable copy of this directory, NumPy, the original arm64 torch 2.17.0.dev20261221 at 3b56baf4, Xcode and a macOS 26+ SDK. The final line needs a Metal GPU. The preparation step uses the two shader generators in the hash-checked local template with recorded score and mask expressions. It creates 25 temporary shader sources in the local `src` directory and verifies them against the measured hashes. It leaves the installed wheel alone.

```sh
python3 prepare.py
shasum -a 256 -c larger/sources.sha256
VECLIB_MAXIMUM_THREADS=1 python3 larger/run.py --offline
VECLIB_MAXIMUM_THREADS=1 python3 larger/run.py > local-run.txt
```

The separate [offline compiler comparison](stride-matrix.json) covers 30 matrix shapes and two variants. Each target entry gives the number of sites, list of alternate ordinals, length of the executable text and SHA-256 digest. See [method and limitations](../METHOD.md).

Assisted by OpenAI Codex
