# Independent check: pad with numpy, add with math.fsum, no code shared with the filter or the other tests. Exact equality.
import math
import sys

import numpy as np
import scipy.ndimage as nd

name = nd.__file__.split("/")[-4]
seed = int(sys.argv[1])
R = int(sys.argv[2])
r = np.random.default_rng(seed)
PAD = {
    "reflect": "symmetric",
    "mirror": "reflect",
    "nearest": "edge",
    "wrap": "wrap",
    "constant": "constant",
    "grid-mirror": "symmetric",
    "grid-wrap": "wrap",
    "grid-constant": "constant",
}


def mean(w):
    if any(math.isnan(v) for v in w) or (math.inf in w and -math.inf in w):
        return math.nan
    if math.inf in w:
        return math.inf
    if -math.inf in w:
        return -math.inf
    return math.fsum(w) / len(w)


def data(kind, n):
    if kind == "unit":
        return r.random(n)
    if kind == "wide":
        return np.ldexp(r.uniform(-1, 1, n), r.integers(-60, 60, n))
    if kind == "fewbits":
        return np.ldexp(r.integers(-15, 16, n).astype(float), r.integers(0, 90, n))
    if kind == "masked":
        x = r.random(n) + 1
        x[r.random(n) < 0.1] = np.nan
        return x
    if kind == "inf":
        x = r.random(n) + 1
        x[r.random(n) < 0.05] = np.inf
        x[r.random(n) < 0.05] = -np.inf
        return x
    if kind == "fill":
        x = r.random(n) + 280
        x[r.random(n) < 0.1] = 1e20
        return x
    if kind == "zeros":
        x = r.random(n)
        x[r.random(n) < 0.7] = 0
        return x
    if kind == "tiny":
        return r.integers(-9, 10, n) * 5e-324
    if kind == "edge":
        return np.ldexp(
            1 - np.ldexp(1.0, -r.integers(20, 54, n)), r.choice([0, 24, 25, 26, 27], n)
        ) * r.choice([-1, 1], n)


kinds = ["unit", "wide", "fewbits", "masked", "inf", "fill", "zeros", "tiny", "edge"]
types = [
    "f8",
    "f8",
    "f8",
    "f4",
    "f4",
    ">f8",
    ">f4",
    "i8",
    "u8",
    "i4",
    "u4",
    "i2",
    "u1",
    "?",
    ">i4",
    ">i8",
]
seen = bad = last = 0
byk = {}
for q in range(R):
    k = kinds[r.integers(len(kinds))]
    t = types[r.integers(len(types))]
    nd_ = int(r.integers(1, 4))
    shape = tuple(int(v) for v in r.integers(1, [60, 14, 8][nd_ - 1] + 1, nd_))
    ax = int(r.integers(nd_))
    size = int(r.integers(1, 12)) if r.random() < 0.8 else int(r.integers(1, 70))
    if t[-2:-1] in ("i", "u"):
        ii = np.iinfo(np.dtype(t))
        x = (
            r.integers(
                ii.min,
                ii.max,
                shape,
                dtype=np.dtype(t).newbyteorder("="),
                endpoint=True,
            )
            if r.random() < 0.5
            else r.integers(0, min(ii.max, 200), shape)
        )
        x = x.astype(t)
        k = "int " + t
    elif t == "?":
        x = r.random(shape) < 0.5
        k = "bool"
    else:
        with np.errstate(all="ignore"):
            x = data(k, int(np.prod(shape))).reshape(shape).astype(t)
    if r.random() < 0.3:
        x = np.repeat(x, 2, axis=-1)[..., ::2]  # not contiguous
    if r.random() < 0.2:
        x = np.flip(x, ax)
    mode = list(PAD)[r.integers(8)]
    n = x.shape[ax]
    if n == 1 and mode == "mirror":
        continue
    cval = [0.0, 1.5, 1e20, np.nan, -np.inf, 3.0, 2.0**40, 0.1][r.integers(8)]
    lo = size // 2
    org = int(r.integers(-lo, size - lo))
    a = lo + org
    b = size - lo - 1 - org
    keep = x.copy()
    kw = {"constant_values": cval} if PAD[mode] == "constant" else {}
    xd = np.moveaxis(x.astype("f8"), ax, -1)
    p = np.pad(xd, [(0, 0)] * (nd_ - 1) + [(a, b)], mode=PAD[mode], **kw)
    out = nd.uniform_filter1d(
        x, size, axis=ax, mode=mode, cval=cval, origin=org, output=np.float64
    )
    assert np.array_equal(x, keep, equal_nan=t[-2:-1] == "f"), "input changed"
    o = np.moveaxis(out, ax, -1).reshape(-1, n)
    p = p.reshape(-1, p.shape[-1])
    for line, pp in zip(o, p.tolist()):
        for i, g in enumerate(line.tolist()):
            e = mean(pp[i : i + size])
            seen += 1
            if g == e or (math.isnan(g) and math.isnan(e)):
                continue
            if math.isfinite(g) and math.isfinite(e) and abs(g - e) <= 4e-16 * abs(e):
                last += 1
                byk[k] = byk.get(k, 0) + 1
                continue
            bad += 1
            if bad <= 4:
                print(
                    "  WRONG",
                    name,
                    k,
                    t,
                    "size",
                    size,
                    mode,
                    cval,
                    "got",
                    g,
                    "exact",
                    e,
                    pp[i : i + size][:6],
                )
print(f"{name}: outputs {seen}, wrong {bad}, last digit differs {last}", byk)
