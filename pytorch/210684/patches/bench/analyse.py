"""Check and summarize the recorded M5 benchmark, without a GPU."""

import json
import statistics as s
from pathlib import Path as P

if not __debug__:
    raise SystemExit("Run without -O")
ls = (P(__file__).resolve().parent / "m5-long.txt").read_text().splitlines()
assert ls[-1] == "Complete" and len(ls) == 36
R = [json.loads(x) for x in ls[:-1]]
assert len({(r["shape"], r["n"], r["heads"]) for r in R}) == 35
assert all(sum(sum(g) for g in r["stride2"].values()) == 0 for r in R)
print(
    "Random positions per variant",
    sum(r["outputs"] for r in R),
    "FP64 samples per variant",
    sum(r["sampled"] for r in R),
)
print("Runs per configuration 10, GPU duration in microseconds per dispatch")
for nm in ["stock", "reciprocal", "limit8", "unit", "guarded"]:
    results = [r["results"][nm] for r in R]
    assert all(
        len(a["us"]) == 10
        and a["median"] == s.median(a["us"])
        and min(a["us"]) > 0
        and not (a["wrong_tags"] or a["repeat_changes"] or a["first_row"])
        for a in results
    )
    ratios = [a["median"] / r["results"]["stock"]["median"] for r, a in zip(R, results)]
    counts = sum(a["different"] for a in results)
    if nm not in ("reciprocal",):
        assert not counts
    print(
        nm,
        "different",
        counts,
        "median change",
        round(100 * (s.median(ratios) - 1), 2),
        "%",
        "faster",
        sum(x < 1 for x in ratios),
        "of",
        len(R),
        "max abs gap vs sample",
        max(a["max_abs"] for a in results),
        "ratio range",
        round(min(ratios), 3),
        round(max(ratios), 3),
    )


def detail(data, name):
    ratios = [
        100 * (r["results"][name]["median"] / r["results"]["stock"]["median"] - 1)
        for r in data
    ]
    return f"{s.median(ratios):+.2f}%"


print("Subset, count, stock us, reciprocal, limit8, unit, guarded")
for key in sorted({(r["n"], r["heads"]) for r in R}) + sorted({r["shape"] for r in R}):
    data = [r for r in R if r["shape"] == key or (r["n"], r["heads"]) == key]
    print(
        key,
        len(data),
        round(s.median(r["results"]["stock"]["median"] for r in data), 2),
        *[detail(data, n) for n in ["reciprocal", "limit8", "unit", "guarded"]],
    )
