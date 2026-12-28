"""Pass a replay directory, a new TSV path and one or more build names."""

import csv
import importlib.util
import statistics
import sys
import time
from pathlib import Path

import numpy as np

root = Path(sys.argv[1])


def load(n):
    p = next((root / "v" / n / "scipy/ndimage").glob("_nd_image.*.so"))
    spec = importlib.util.spec_from_file_location("_nd_image", p)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m.uniform_filter1d


out = sys.argv[2]
tags = sys.argv[3:]
f = {t: load(t) for t in tags}
r = np.random.default_rng(2812)
S = (600, 2000)
x = r.random(S)
y = np.empty_like(x)
yy, xx = np.ogrid[:600, :2000]
blob = np.exp(-((yy - 300) ** 2 + (xx - 1000) ** 2) / (2 * 45.0**2))
cases = {
    "unit": x,
    "gauss": blob,
    "nan1": np.where(x < 0.01, np.nan, x + 1),
    "fill1": np.where(x < 0.01, 1e20, x + 1),
    "wide": np.exp(r.normal(0, 8, S)),
    "signed": r.normal(size=S) * np.exp(r.normal(0, 8, S)),
}
with open(out, "x") as raw:
    w = csv.writer(raw, delimiter="\t", lineterminator="\n")
    w.writerow(["name", "width", "round", "build", "ns_per_output"])
    print("case k", *tags, flush=True)
    for name, a in cases.items():
        for k in (5, 51):
            hist = {t: [] for t in tags}
            for i in range(9):
                for t in tags[i % len(tags) :] + tags[: i % len(tags)]:
                    begin = time.perf_counter_ns()
                    f[t](a, k, 1, y, 2, 0.0, 0)
                    elapsed = (time.perf_counter_ns() - begin) / a.size
                    if i:
                        hist[t].append(elapsed)
                        w.writerow([name, k, i, t, elapsed])
            print(
                name,
                k,
                *[round(statistics.median(hist[t]), 3) for t in tags],
                flush=True,
            )
