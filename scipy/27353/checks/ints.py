"""Whole numbers must give the same bits as main. ints.py DIR SEED ROUNDS"""

import glob
import importlib.util
import sys

import numpy as np


def load(v):
    p = glob.glob(f"{sys.argv[1]}/v/{v}/scipy/ndimage/_nd_image.*")[0]
    s = importlib.util.spec_from_file_location("_nd_image", p)
    m = importlib.util.module_from_spec(s)
    s.loader.exec_module(m)
    return m


A, B = load("main"), load("final")
r = np.random.default_rng(int(sys.argv[2]))
cells = bad = 0
for q in range(int(sys.argv[3])):
    sh = (
        tuple(int(v) for v in r.integers(1, 60, int(r.integers(1, 4))))
        if q % 50
        else (int(r.integers(5000, 60000)),)
    )
    dt = str(r.choice(["u1", "i1", "u2", "i2", "u4", "i4", "f4", "f8"]))
    hi = {
        "u1": 255,
        "i1": 127,
        "u2": 65535,
        "i2": 32767,
        "u4": 2**32 - 1,
        "i4": 2**31 - 1,
        "f4": 2**24,
        "f8": 2**40,
    }[dt]
    x = r.integers(
        0 if dt[0] == "u" else -hi, hi, sh, dtype="i8", endpoint=True
    ).astype(dt)
    w = int(r.integers(1, 80))
    o = int(r.integers(-(w // 2), w - w // 2))
    ax = int(r.integers(len(sh)))
    mode = int(r.integers(5))
    od = str(r.choice(["f8", "f4", dt]))
    a = np.empty(sh, od)
    b = np.empty(sh, od)
    A.uniform_filter1d(x, w, ax, a, mode, 3.0, o)
    B.uniform_filter1d(x, w, ax, b, mode, 3.0, o)
    cells += a.size
    bad += int(a.tobytes() != b.tobytes())
print("whole numbers, outputs", cells, "arrays with a different bit", bad)
