"""DuckDB 2.0.1 release-wheel plan comparison. No private inputs required."""

import time, sys, duckdb, csv, statistics as st, json, tempfile
from pathlib import Path

assert duckdb.__version__ == "2.0.1"
N = 4792321


def proc(c, opt, sql):
    c.execute("SET disabled_optimizers='" + ("partitioned_execution" if opt else "") + "'")
    t = time.perf_counter()
    prof = json.loads(c.execute("explain (analyze, format json) " + sql).fetchone()[1])
    return prof, (time.perf_counter() - t) * 1e3


def walk(op):
    for n in op:
        yield n
        yield from walk(n.get("children", []))


def scenario(name, n, mb, key, threads, reps, w):
    with tempfile.TemporaryDirectory(dir=".") as folder:
        c = duckdb.connect(
            config={"memory_limit": str(mb) + "MB", "threads": 1, "temp_directory": folder}
        )
        c.execute(
            f"CREATE TABLE t AS SELECT 'aaaaaaaaaaaaBxxx' a, ({key})::INT b FROM range({n}) r(i)"
        )
        c.execute(f"SET threads={threads}")
        q = "select a,b from t order by a,b"
        page = max(33546, int(n * 0.007) + 1)
        for kind, sql in [("page", q + " limit 1 offset " + str(page)), ("full", q)]:
            vals = [[], []]
            mem = [[], []]
            spill = [[], []]
            scanned = [[], []]
            plans = [set(), set()]
            for rep in range(-1, reps):
                for opt in [0, 1] if rep % 2 == 0 else [1, 0]:
                    p, wall = proc(c, opt, sql)
                    ops = list(walk(p["operator"]))
                    label = "split" if any(o["type"] == "UNION" for o in ops) else "whole"
                    plans[opt].add(label)
                    assert label == "whole" or not opt
                    if kind == "page":
                        t = time.perf_counter()
                        out = c.execute(sql).fetchall()
                        dt = (time.perf_counter() - t) * 1000
                        assert out == [("aaaaaaaaaaaaBxxx", page)], out
                    else:
                        dt = p["query"]["total_time"] * 1000
                        assert (
                            sum(o["intermediate_rows"] for o in ops if o["type"] == "ORDER_BY") == n
                        )
                    if rep < 0:
                        continue
                    pk = p["system"]["peak_buffer_memory"] / 1e6
                    temp = p["system"]["peak_temp_dir_size"] / 1e6
                    rows = p["query"]["total_rows_scanned"]
                    vals[opt].append(dt)
                    mem[opt].append(pk)
                    spill[opt].append(temp)
                    scanned[opt].append(rows)
                    w.writerow(
                        [
                            name,
                            n,
                            mb,
                            threads,
                            kind,
                            rep,
                            "disabled" if opt else "default",
                            label,
                            round(dt, 3),
                            round(pk, 1),
                            round(temp, 1),
                            rows,
                        ]
                    )
            print(
                name,
                kind,
                plans,
                "time ms, peak buffer MB, temp MB, rows",
                [[round(st.median(v[i]), 2) for i in [0, 1]] for v in [vals, mem, spill, scanned]],
                "whole / default",
                round(st.median(vals[1]) / st.median(vals[0]), 3),
                flush=True,
            )
        c.close()


cases = [
    ("original", N, 1500, "i", 1, 8),
    ("tight", N, 300, "i", 1, 6),
    ("two_workers", N, 1500, "i", 2, 4),
    ("large", 122880 * 96, 2000, "i", 1, 6),
    ("reversed_groups", 122880 * 96, 2000, "(i//122880)*122880 + 122879 - (i%122880)", 1, 6),
]
with open(sys.argv[1], "w", newline="") as f:
    w = csv.writer(f)
    w.writerow(
        "case,rows,budget_MB,threads,query,pair,optimiser,plan,ms,peak_buffer_MB,peak_temp_MB,rows_scanned".split(
            ","
        )
    )
    for params in cases:
        scenario(*params, w)
        f.flush()
