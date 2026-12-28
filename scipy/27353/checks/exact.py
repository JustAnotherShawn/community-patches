import math
import sys
from fractions import Fraction

import numpy as np
from scipy.ndimage import uniform_filter1d


def calc(x):
    if any(math.isnan(v) for v in x) or (np.inf in x and -np.inf in x):
        return math.nan
    if np.inf in x:
        return math.inf
    if -np.inf in x:
        return -math.inf
    t = sum(Fraction(float(v)) for v in x)
    try:
        return float(t) / len(x)
    except OverflowError:
        return float(t / len(x))


def test(x, w, group):
    global seen, bad, ulp
    a = np.array(x, dtype=float)
    z = uniform_filter1d(a, w, origin=-(w // 2), mode="constant")[: len(a) - w + 1]
    for j, got in enumerate(z):
        exp = calc(x[j : j + w])
        seen += 1
        if (math.isnan(exp) and math.isnan(got)) or got == exp:
            continue
        if (
            math.isfinite(exp)
            and math.isfinite(got)
            and abs(got - exp) <= math.ulp(exp)
        ):
            ulp += 1
            if ulp < 2:
                print("1 ulp", group, j, w, got, exp)
            continue
        bad += 1
        if bad < 4:
            print("FAIL", group, j, w, got, exp, x[j : j + min(7, w)])


rng = np.random.default_rng(3487)
mx = sys.float_info.max
tiny = math.ulp(0.0)
pool = [
    0.0,
    -0.0,
    tiny,
    -tiny,
    mx,
    -mx,
    1e308,
    -1e308,
    float("inf"),
    -float("inf"),
    math.nan,
    1.0,
    -1.0,
    281.0,
    1e40,
    -1e40,
    1e20,
    -1e20,
]
seen = bad = ulp = 0
for w in (
    [1e40, 1e20, 281.0, -1e20, -1e40],
    [1e308, 1e308, -1e308],
    [1e308, 1e308, -np.inf],
    [1e308, 1e308],
    [1e60, 1e40, 1.0, -1e40, -1e60],
    [1e308, -1e308, tiny, 1.0, -1.0],
):
    test([*w, 0, *w], len(w), "w")
for i in range(2300):
    k = int(rng.integers(1, 23))
    n = int(rng.integers(12, 120))
    size = n + k - 1
    if i % 4 == 0:
        x = rng.choice(pool, size)
    if i % 4 == 1:
        x = rng.bit_generator.random_raw(size).view("d")
    if i % 4 == 2:
        e = int(rng.integers(-1040, 980))
        spread = int(rng.integers(0, 34))
        x = np.ldexp(rng.uniform(-1, 1, size), rng.integers(e, e + spread + 1, size))
    if i % 4 == 3:
        x = np.ldexp(rng.uniform(-1, 1, size), rng.integers(-1050, 1024, size))
        x[1::2] = -x[::2][: len(x) // 2]
    test(x.tolist(), k, "random" + str(i))
print("checked", seen, "over 1 ulp", bad, "one ulp", ulp)
assert not (bad or ulp)
