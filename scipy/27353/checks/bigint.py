"""Independent binary64 sum oracle. Run bigint.py SEED TRIALS."""

# Independent of the exact fallback: plain Python integers in units of 2**-1074. int/int is correctly rounded in Python.
import math
import sys

import numpy as np
import scipy.ndimage as nd
from scipy.ndimage import uniform_filter1d

name = nd.__file__.split("/")[-4]
seed = int(sys.argv[1])
r = np.random.default_rng(seed)
ONE = 1 << 1074
trials = int(sys.argv[2])


def units(v):
    m, e = math.frexp(v)
    m = int(m * 2**53)
    e += 1074 - 53
    return m << e if e >= 0 else m >> -e


MX = np.finfo(float).max
pool = np.array(
    [
        0.0,
        -0.0,
        5e-324,
        -5e-324,
        MX,
        -MX,
        1e308,
        -1e308,
        np.inf,
        -np.inf,
        np.nan,
        1.0,
        -1.0,
        281.0,
        1e40,
        -1e40,
        1e20,
        -1e20,
        2.0**53,
        2.0**-53,
        2.2250738585072014e-308,
        3.0,
        0.1,
    ]
)


def make(kind, n):
    s = r.choice([-1.0, 1.0], n)
    if kind == 0:
        return r.choice(pool, n)
    if kind == 1:
        return r.integers(0, 2**64, n, dtype=np.uint64, endpoint=False).view("f8")
    if kind == 2:
        return s * np.ldexp(r.random(n) + 1, r.integers(-1070, 1023, n))
    if kind == 3:
        x = s * np.ldexp(r.random(n) + 1, r.integers(-500, 500, n))
        x[1::2] = -x[:-1:2][: len(x[1::2])]
        x[r.random(n) < 0.1] = 1.0
        return x  # deep cancellation
    if kind == 4:
        return s * np.ldexp(1.0, r.integers(-1074, 1024, n))
    if kind == 5:
        return s * np.ldexp(
            r.integers(1, 8, n).astype(float),
            r.choice([0, 1, 52, 53, 54, 106, 107, 108], n),
        )  # ties
    if kind == 6:
        x = np.ldexp(r.random(n) + 1, 1020 + r.integers(0, 4, n))
        return s * x
    if kind == 7:
        return s * r.integers(0, 2 ** int(r.integers(1, 60)), n) * 5e-324
    if kind == 8:
        x = r.random(n) + 1
        x[r.random(n) < 0.03] = np.nan
        x[r.random(n) < 0.02] = np.inf
        x[r.random(n) < 0.02] = -np.inf
        return x
    return s * np.exp(r.normal(0, 30, n))


seen = bad = over = 0
ks = [0] * 10
for trial in range(trials):
    kind = int(r.integers(10))
    k = int(r.integers(1, 25)) if r.random() < 0.8 else int(r.integers(1, 400))
    n = int(r.integers(1, 500)) + k - 1
    x = make(kind, n)
    y = uniform_filter1d(x, k, origin=-(k // 2), mode="constant")[: n - k + 1].tolist()
    samples = x.tolist()
    fin = [math.isfinite(v) for v in samples]
    U = [units(v) if f else 0 for v, f in zip(samples, fin)]
    s = sum(U[:k])
    nan = pos = neg = 0
    for v, f in zip(samples[:k], fin):
        if not f:
            nan += math.isnan(v)
            pos += v == math.inf
            neg += v == -math.inf
    for i in range(n - k + 1):
        if i:
            s += U[i + k - 1] - U[i - 1]
            if not fin[i - 1]:
                v = samples[i - 1]
                nan -= math.isnan(v)
                pos -= v == math.inf
                neg -= v == -math.inf
            if not fin[i + k - 1]:
                v = samples[i + k - 1]
                nan += math.isnan(v)
                pos += v == math.inf
                neg += v == -math.inf
        if nan or (pos and neg):
            e = math.nan
        elif pos or neg:
            e = math.inf if pos else -math.inf
        else:
            try:
                e = (s / ONE) / k
            except OverflowError:
                e = s / (ONE * k)
                over += 1
        g = y[i]
        seen += 1
        ks[kind] += 1
        if g != e and not (math.isnan(g) and math.isnan(e)):
            bad += 1
            if bad < 4:
                print("WRONG", name, kind, k, g, e, samples[i : i + k][:6])
print(
    f"{name} seed {seed} trials {trials}: outputs {seen}, wrong {bad}, sums too large for a double {over}, smallest group {min(ks)}"
)

if bad or not min(ks):
    raise SystemExit(1)
