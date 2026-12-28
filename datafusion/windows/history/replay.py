"""Compare the stock and patched qc runners on expired-prefix controls."""
import collections
import json
import math
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
GRID = """
SELECT g, t, VAR_POP(r) OVER w AS v, STDDEV_POP(r) OVER w AS sd
FROM t {where}
WINDOW w AS (PARTITION BY g ORDER BY t ROWS BETWEEN 1 PRECEDING AND CURRENT ROW)
"""
PAIR = """
SELECT i, corr(y,x) OVER w AS c, covar_pop(y,x) OVER w AS cov,
       regr_slope(y,x) OVER w AS slope
FROM (VALUES {prefix}
 (1,CAST(1 AS DOUBLE),CAST(4 AS DOUBLE)), (2,CAST(2 AS DOUBLE),CAST(2 AS DOUBLE))) AS s(i,x,y)
WINDOW w AS (ORDER BY i ROWS BETWEEN 1 PRECEDING AND CURRENT ROW)
ORDER BY i
"""


def rows(exe, sql, table=None):
    query = sql if isinstance(sql, Path) else root / "input.sql"
    if not isinstance(sql, Path):
        query.write_text(sql)
    args = ["run", table] if table else ["sql"]
    text = subprocess.check_output([exe, *args, query, "8192", "1"], text=True)
    if "# ERROR" in text or text.count("# ") != 1:
        raise RuntimeError(text[:200])
    return [line.split("\t") for line in text.splitlines() if not line.startswith("# ")]


def grid(exe, control):
    where = "WHERE t > 0" if control else ""
    data = rows(exe, GRID.format(where=where), root / "grid.tsv")
    counts = collections.Counter(dict(zero=0, negative=0, positive=0, nan_sd=0))
    seen = set()
    for group, i, variance, std in data:
        if i != "2":
            continue
        assert int(group) not in seen
        seen.add(int(group))
        v, sd = float(variance), float(std)
        assert math.isfinite(v)
        assert math.isnan(sd) if v < 0 else sd == math.sqrt(v)
        counts["zero" if v == 0 else "negative" if v < 0 else "positive"] += 1
        counts["nan_sd"] += int(math.isnan(sd))
    assert seen == set(range(1, 10001))
    return counts


def measure(exe):
    prefix = "(0,CAST(1e9 AS DOUBLE),CAST(1e9 AS DOUBLE)),"
    pair = [list(map(float, rows(exe, PAIR.format(prefix=p))[-1][1:])) for p in (prefix, "")]
    v = rows(exe, HERE / "then.sql")
    assert len(v) == 6 and v[-1][0] == "5"
    examples = rows(exe, HERE / "one-more-row.sql")
    assert [row[0] for row in examples] == ["1", "2", "3", "4"]
    return dict(grid=grid(exe, False), no_prefix=grid(exe, True),
                final_five=float(v[-1][1]), identical_pairs=examples,
                corr_covar_slope_with_prefix=pair[0], corr_covar_slope_fresh=pair[1])


if __name__ == "__main__":
    if not __debug__ or len(sys.argv) != 3:
        raise SystemExit("Use python3.12 -B replay.py STOCK_QC CANDIDATE_QC with assertions enabled")
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        with (root / "grid.tsv").open("w") as f:
            for a in range(1, 101):
                for b in range(1, 101):
                    for i, n in enumerate((a, b, b)):
                        bits = struct.pack(">d", n).hex()
                        print((a - 1) * 100 + b, i, bits, bits, 1, n, sep="\t", file=f)
        stock, candidate = map(measure, sys.argv[1:])
        print(json.dumps(dict(stock=stock, candidate=candidate), indent=2, allow_nan=False))
        for result in (stock, candidate):
            assert result["no_prefix"]["zero"] == 10000
            assert result["corr_covar_slope_fresh"] == [-1, -0.5, -2]
        assert candidate["grid"]["zero"] == 10000
        assert candidate["final_five"] == 2
        assert candidate["corr_covar_slope_with_prefix"] == [-1, -0.5, -2]
        assert all((float(v), float(sd), flag) == (0, 0, "1")
                   for _, v, sd, flag in candidate["identical_pairs"])
