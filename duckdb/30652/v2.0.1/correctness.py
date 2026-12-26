"""Use two independent executable builds with no disabled optimisers on any trial."""

import csv, json, os, re, sys, tempfile, subprocess
from pathlib import Path

base = Path(__file__).resolve().parent


def run(exe, sql):
    with tempfile.TemporaryDirectory() as root:
        p = subprocess.run(
            [str(exe.resolve()), "-batch", "-bail", "-noheader", "-csv", ":memory:"],
            input="SET threads=1; SET memory_limit='1500MB';\n" + sql,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            encoding="utf-8",
            cwd=root,
            env=dict(os.environ, HOME=root, CFFIXED_USER_HOME=root),
            timeout=135,
        )
        if p.returncode:
            raise RuntimeError(p.stderr)
        return p.stdout.strip()


cases = [
    (1, 39 * 122880),
    (1, 39 * 122880 + 1),
    (1, 40 * 122880),
    (2, 79 * 122880),
    (2, 79 * 122880 + 1),
]


def test(exe, build, t, n, writer):
    off = int(n * 0.007)
    sql = f"""CREATE TABLE t AS SELECT i::INT AS b, 'aaaaaaaaaaaaBxxx' AS fixed,
        IF(i={n-1},'aaaaaaaaaaaaAxxx','aaaaaaaaaaaaBxxx') AS varied FROM range({n}) AS r(i);
SET threads={t};
SELECT stats(fixed)=stats(varied),stats(fixed).approx_unique,stats(varied).approx_unique FROM t LIMIT 1;
SELECT count(distinct fixed),count(distinct varied) FROM t;
SELECT b FROM t ORDER BY varied,b LIMIT 1 OFFSET {off-1};
SELECT b FROM t ORDER BY varied,b LIMIT 1 OFFSET {off};
EXPLAIN SELECT b FROM t ORDER BY varied,b LIMIT 1 OFFSET {off};
"""
    result = run(exe, sql)
    s, counts, x, y, plan = result.split("\n", 4)
    assert counts == "1,2", counts
    a = int(x)
    b = int(y)
    r = [
        build,
        t,
        n,
        *s.split(","),
        int(off - 1),
        a,
        off - 2,
        off,
        b,
        off - 1,
        "UNION" if re.search(r"\bunion\b", plan, re.I) else "unsplit",
        "PASS" if (a, b) == (off - 2, off - 1) else "WRONG",
    ]
    print(*r, flush=True)
    writer.writerow(r)
    if build == "patched":
        assert r[-1] == "PASS", r


with open(base / "boundaries.csv", "w", newline="") as f:
    w = csv.writer(f)
    w.writerow(
        "build,threads,rows,identical_stats,est_distinct_fixed,est_distinct_varied,offset1,actual1,expect1,offset2,actual2,expect2,second_plan,status".split(
            ","
        )
    )
    for t, n in cases:
        for exe, label in zip(sys.argv[1:3], ["stock", "patched"]):
            test(Path(exe), label, t, n, w)
            f.flush()
