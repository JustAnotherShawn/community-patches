"""uniform_filter1d through the Python API against a fresh exact sum of every window. api.py SEED ROUNDS"""

import math
import sys

import numpy as np
from scipy import ndimage as nd

r = np.random.default_rng(int(sys.argv[1]))
N = int(sys.argv[2])
bad = cells = 0
M = {
    "reflect": "symmetric",
    "nearest": "edge",
    "mirror": "reflect",
    "wrap": "wrap",
    "constant": "constant",
}
fs = np.frompyfunc(lambda *a: math.fsum(a), 1, 1)


def want(x, w, ax, mode, cval, o):
    x = np.moveaxis(x, ax, -1)
    a = w // 2 + o
    b = w - 1 - a
    kw = {"constant_values": cval} if mode == "constant" else {}
    p = np.pad(x, [(0, 0)] * (x.ndim - 1) + [(a, b)], mode=M[mode], **kw)
    v = np.lib.stride_tricks.sliding_window_view(p, w, axis=-1)
    out = np.empty(v.shape[:-1])
    for i in np.ndindex(out.shape):
        f = v[i]
        out[i] = math.fsum(f) / w if np.isfinite(f).all() else np.sum(f)
    return np.moveaxis(out, -1, ax)


for q in range(N):
    nd_ = int(r.integers(1, 4))
    sh = tuple(int(s) for s in r.integers(1, 14, nd_))
    ax = int(r.integers(-nd_, nd_))
    w = int(r.choice([1, 2, 3, 4, 5, 9, 20]))
    o = int(r.integers(-(w // 2), w - w // 2))
    mode = str(r.choice(list(M)))
    cval = float(r.choice([0, 1.5, 1e20, np.nan, -np.inf]))
    dt = r.choice(["f8", "f4", "i2", "u1", "i8", "c16", ">f8"])
    x = r.normal(0, 50, sh)
    kind = int(r.integers(7))
    if kind == 1:
        x[r.random(sh) < 0.08] = 1e20
    if kind == 2:
        x[r.random(sh) < 0.05] = np.nan
    if kind == 3:
        x[r.random(sh) < 0.05] = np.inf
        x[r.random(sh) < 0.03] = -np.inf
    if kind == 4:
        x = np.round(x)
    if kind == 5:
        x = np.round(x)
        x[r.random(sh) < 0.05] = r.choice([2.0**52, 1e15, -1e20, 0.5, np.nan])
    if kind == 6:
        x *= 10.0 ** r.integers(-200, 200, sh)
    if dt[0] in "iu":
        x = np.clip(np.nan_to_num(np.round(x), posinf=3, neginf=0), 0, 120)
        cval = 1.0
    x = x.astype(dt) if dt != "c16" else x + 1j * r.normal(0, 9, sh)
    if r.random() < 0.3:
        x = x[..., ::-1]
    if r.random() < 0.3:
        x = np.asfortranarray(x)
    out = np.float64 if dt != "c16" else np.complex128
    if mode == "mirror" and sh[ax] == 1:
        continue
    if dt == "f8" and r.random() < 0.3 and x.flags.writeable:
        y = x.copy()
        nd.uniform_filter1d(y, w, axis=ax, mode=mode, cval=cval, origin=o, output=y)
    else:
        y = nd.uniform_filter1d(
            x, w, axis=ax, mode=mode, cval=cval, origin=o, output=out
        )
    parts = [(y, x)] if dt != "c16" else [(y.real, x.real), (y.imag, x.imag)]
    for k, (yy, xx) in enumerate(parts):
        e = want(xx.astype("f8"), w, ax, mode, cval if k == 0 else 0.0, o)
        cells += e.size
        big = np.isfinite(e)
        ok = np.where(
            big,
            np.abs(yy - e) <= 1e-13 * np.maximum(np.abs(e), 1e-3),
            (np.isnan(yy) & np.isnan(e)) | (yy == e),
        )
        if not ok.all():
            bad += int((~ok).sum())
print(sys.argv[1], nd.__file__.split("/")[-4], "outputs", cells, "wrong", bad)
