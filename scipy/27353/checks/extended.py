"""Independent API check for a SciPy build with the candidate applied."""

import math
from fractions import Fraction
from sys import float_info

import numpy as np
from scipy.ndimage import uniform_filter1d

rng = np.random.default_rng(2735301)
n = 0
huge = 0


def check(x, k):
    global n, huge
    y = uniform_filter1d(x, k, mode="constant", origin=-(k // 2))
    f = [Fraction(float(v)) for v in x]
    s = sum(f[:k])
    for i in range(len(f) - k + 1):
        if i:
            s += f[i + k - 1] - f[i - 1]
        try:
            expected = float(s) / k
        except OverflowError:
            expected = float(s / k)
            huge += 1
        assert y[i] == expected, (k, i, y[i], expected)
        n += 1


# Every power of two, plus exact halfway cases and the neighbouring subnormal.
u = math.ulp(0.0)
for sign in (1, -1):
    samples = []
    for e in range(-1074, 1024):
        x = sign * math.ldexp(1.0, e)
        half = math.ulp(x) / 2
        samples.extend([x, half, -u, 0.0, x, half, u, -x, x, -x])
    check(np.array(samples), 3)
# Hit the two-part arithmetic cutoff from either side, plus very long filters.
for k in [
    1,
    2,
    3,
    4,
    5,
    7,
    11,
    15,
    16,
    17,
    31,
    32,
    33,
    64,
    65,
    127,
    128,
    129,
    511,
    512,
    513,
    1024,
    2049,
    65535,
]:
    for off in (-1, 0, 1):
        x = rng.uniform(-1, 1, 2 * k + 127)
        x[::3] *= 2.0 ** (26 - (k - 1).bit_length() + off)
        check(x, k)
    for sign in (1.0, -1.0):
        x = np.full(k + 5, sign * float_info.max)
        check(x, k)
# Same ordinary data fed to both arithmetic paths with an unrelated extreme.
for k in [3, 4, 15, 32, 101, 501]:
    x = rng.normal(100.0, 2.0, 4097)
    first = uniform_filter1d(x, k, origin=-(k // 2))
    for fill in [0.0, 1e20, np.nan, np.inf, -float_info.max]:
        z = x.copy()
        z[2048] = fill
        y = uniform_filter1d(z, k, origin=-(k // 2))
        np.testing.assert_array_equal(first[: 2049 - k], y[: 2049 - k])
        np.testing.assert_array_equal(first[2049:], y[2049:])
print(f"exact comparisons {n}, including {huge} overflow cases, no failures")
print("30 unchanged-region comparisons passed")
