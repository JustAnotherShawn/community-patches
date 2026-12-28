# Can a value outside a window change its mean?

[Original report #27353](https://github.com/scipy/scipy/issues/27353) · [Quick check](reproduce.py) · [Candidate patch](scipy-27353.patch) · [Test output](results/replay.txt) · [Timings](results/medians.txt)

Once the first sample leaves this three-point window, the remaining values are 280, 281 and 282. Their average is **281**. On [SciPy 2abb38d4](https://github.com/scipy/scipy/commit/2abb38d46c506749707cc1f00302f8106f9c3eb9) we got **0**. With the patch we got **281**.

```python
from scipy.ndimage import uniform_filter1d

x = [1e20, 280., 281., 282., 283., 284.]
print(uniform_filter1d(x, 3)[2])
```

The running sum loses the small terms while the large one is present. Subtracting the large one later cannot recover them. The [original report](https://github.com/scipy/scipy/issues/27353) includes a 2-D example as well.

We started with this report and tested two more questions. Can an identical window give a different answer when shifted along the line? Can a filter with a width of one change a number?

| Check | Stock | Patched | Expected |
| --- | --- | --- | --- |
| First complete window after 1e20 leaves | 0 | 281 | 281 |
| Two copies of the same five samples | 0 and 0 | 56.2 and 56.2 | 56.2 and 56.2 |
| Width one, default output for NumPy longlong | 9007199254740992 | 9007199254740993 | 9007199254740993 |

The five samples are `[1e40, 1e20, 281., -1e20, -1e40]`. An earlier compensated version gave **0 and 56.2** at different positions. That is why the candidate retains a slower fallback. The [short script](reproduce.py) prints all three examples without rebuilding SciPy.

## What changed

The combined patch changes `ni_filters.c` and its Python tests. The four [review steps](series/) produce the same source when applied in filename order. Choose either the combined patch or all four steps.

1. [Window sums](series/01-full.patch) keep the existing running sum for safe small integers. For ordinary floating-point ranges, the filter splits each significand into two parts whose separate updates fit exactly. For wider ranges, it joins the end of one block and the start of the next, tracking rounding losses. If the two ends of the error interval round differently, it recomputes the group using a 34-word integer accumulator.
2. [Width-one copies](series/02-identity.patch) preserve large 64-bit integers before conversion to double. Copying from the double buffer would already have lost the low bits.
3. [Nonfinite values](series/03-nonfinite.patch) use separate counts for NaN and each sign of infinity, keeping them local to their windows. Bypassing compensated addition for those groups also avoids a spurious invalid-operation flag in the C checks. This overlaps with [#7818](https://github.com/scipy/scipy/issues/7818).
4. [Equivalent integer types](series/04-longlong.patch) cover the default output allocation for NumPy longlong and ulonglong. On the test machine the output has a different type number even though it represents the same range. Testing only an explicit output buffer missed this.

The target for finite inputs is to round the exact sum of the binary64 samples once, then divide by the width. If rounding the sum would overflow, division happens before the result is scaled back. A rounded sum followed by division can differ from rounding the mathematical mean just once. Wider filters and conversions between signed and unsigned types still use double line buffers.

## Evidence

On Apple M5, macOS 27.0 arm64 and Apple Clang 21, the [clean replay](results/replay.txt) built the stock and patched `_nd_image` extensions over separate copies of a SciPy 2.0.0rc1 wheel. Python 3.15.2, NumPy 2.5.5, pytest 9.2.0 and Hypothesis 6.179.0 were used.

| Check | Patched result |
| --- | --- |
| SciPy ndimage test directory | 5,643 passed, 12 skipped, 1 expected failure |
| [Candidate regressions](checks/test_candidate.py) and [comparison tests](checks/test_others.py) | 68 + 8 passed, overlapping with the suite |
| [Independent Python integer reference](checks/bigint.py) | 5,958,268 outputs matched, including 333,718 sums too large for a double |
| [Width-one integer tests](checks/identity64.py) | 4,613,120 outputs matched across aliases, byte orders, default outputs and overlapping views |
| [Rounding ties near overflow](checks/overflow_ties.py) | 24 outputs matched a rational reference |
| [C path comparison](checks/exact_check.c) | 26,217,010 outputs agreed with the wide accumulator |

The Python reference represents finite values in units of 2^-1074. With the same seed and 24,000 trials, [stock](results/stock-bigint.txt) differed on 3,400,416 outputs. That includes small rounding differences, and the synthetic inputs deliberately stress cancellation, overflow and subnormals. This is not an estimate of ordinary error rates. The C comparison shares the fallback implementation. The Python reference checks it independently.

The replay also runs the extracted arithmetic at three optimisation levels and under address and undefined-behaviour sanitizers. The full SciPy project suite, other processors, GCC, MSVC and non-default rounding modes have not been verified in this run.

## Cost

Median nanoseconds per output at width 51, using a preallocated 600 by 2,000 binary64 output array. The [benchmark](checks/bench.py) rotates the order of the builds, warms them up once and measures eight passes. [Raw timings](results/times.tsv) include widths 5 and 51.

| Input | Stock | Patched |
| --- | ---: | ---: |
| Uniform random | 1.008 | 1.356 |
| 1% fill values of 1e20 | 1.004 | 4.185 |
| 1% NaNs | 1.013 | 4.855 |
| Wide lognormal | 1.008 | 5.308 |

Correctness took priority here. The ordinary random case costs about 35% more on this machine. Extreme inputs can cost over five times as much. Each group processes at most two widths of samples, so the work remains linear in the padded line length. Additional scratch space for the compensated path is two doubles per element of the smaller of the width and line length, reused across lines.

## Run it

From this directory, run the short check on an installed SciPy or run the tests directly. Failures on stock are expected.

```bash
python3 reproduce.py
python3 -m pytest -q checks/test_candidate.py
```

For the full replay, use an existing SciPy Git checkout containing the pinned commit, a compatible installed wheel and test dependencies, Bash, Git and a C17 compiler with 128-bit integers and sanitizer support. Pick a new scratch directory. The script uses git archive and leaves the checkout and installed wheel unchanged.

```bash
shasum -a 256 -c SHA256SUMS
export PYTHON=python3.15
bash replay.sh /path/to/scipy /tmp/scipy-27353-check
"$PYTHON" checks/bench.py /tmp/scipy-27353-check /tmp/scipy-27353-check/times.tsv main final
PYTHONPATH=/tmp/scipy-27353-check/v/main "$PYTHON" checks/bigint.py 2735303 24000
```

The last command is a separate stock control and exits with a failure status when it detects differences. In the logs, `main` is the pinned source and `final` is the combined candidate.

## Credits

Thanks to the original reporter, [haozhe-feng1111 for the block approach in #27390](https://github.com/scipy/scipy/pull/27390) and [Akay-74 for the compensated approach in #27392](https://github.com/scipy/scipy/pull/27392). The eight comparison cases are adapted from their tests at [2578fc17](https://github.com/scipy/scipy/pull/27390/commits/2578fc17af3cda726911fc0ac8172b725888ece4) and [263c1e3c](https://github.com/scipy/scipy/pull/27392/commits/263c1e3c067f83adc8e6296a148483815cb9db77). See [SciPy's license](LICENSE.txt).

Assisted by Claude and OpenAI Codex. Both contributed implementation code, regression tests and numerical checks. The patch, tests and timings are available for anyone working on the issue to use or adapt.
