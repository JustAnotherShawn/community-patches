"""Time paired full sorts of a file-backed genuinely constant string column. A fresh connection per trial."""

from pathlib import Path
import tempfile, duckdb, re, sys, subprocess, statistics as st, json, csv, os

assert duckdb.__version__ == "2.0.1"


def walk(nodes):
    for node in nodes:
        yield node
        yield from walk(node.get("children", []))


n = 122880 * 96
sql = "SELECT a,b FROM t ORDER BY a,b"
with tempfile.TemporaryDirectory(dir=".") as tmp, open("disk.csv", "w", newline="") as f:
    path = Path(tmp).resolve() / "t.db"
    w = csv.writer(f)
    w.writerow(
        [
            "budget_MB",
            "rep",
            "option",
            "plan",
            "ms",
            "peak_buffers_MB",
            "temp_MB",
            "spill_MB",
            "rows",
        ]
    )
    with duckdb.connect(str(path), config={"threads": 1}) as c:
        c.execute(
            f"CREATE TABLE t AS SELECT 'aaaaaaaaaaaaBxxx' AS a, i::INTEGER AS b FROM range({n}) r(i)"
        )
        c.execute("CHECKPOINT")
    print("rows", n, "file_bytes", path.stat().st_size, flush=True)
    for mem in [2000, 350, 220, 260]:
        default = []
        for label, exe in zip(["stock", "guard"], sys.argv[1:3]):
            command = [
                str(Path(exe).resolve()),
                "-readonly",
                "-batch",
                "-csv",
                "-noheader",
                str(path),
            ]
            result = subprocess.run(
                command,
                input=f"SET threads=1; SET memory_limit='{mem}MB'; EXPLAIN {sql};",
                text=True,
                check=True,
                capture_output=True,
            )
            default.append("split" if re.search(r"\bunion\b", result.stdout, re.I) else "whole")
        print("binary plans", mem, default, flush=True)
        vals = {k: [] for k in [0, 1]}
        for i in range(-1, 6):
            for j in [0, 1] if i % 2 == 0 else [1, 0]:
                with duckdb.connect(
                    str(path),
                    read_only=True,
                    config={
                        "threads": 1,
                        "memory_limit": str(mem) + "MB",
                        "temp_directory": str(path.parent / "spill"),
                    },
                ) as c:
                    if j:
                        c.execute("SET disabled_optimizers='partitioned_execution'")
                    p = json.loads(c.execute("EXPLAIN (ANALYZE, FORMAT JSON) " + sql).fetchone()[1])
                    ops = list(walk(p["operator"]))
                    rows = sum(o["intermediate_rows"] for o in ops if o["type"] == "ORDER_BY")
                    assert rows == n
                    plan = "split" if any(o["type"] == "UNION" for o in ops) else "whole"
                    if default:
                        assert plan == default[j]
                    dt = p["query"]["total_time"] * 1000
                    system = p["system"]
                    metrics = [dt] + [
                        system[k] / 1e6
                        for k in ["peak_buffer_memory", "peak_temp_dir_size", "total_bytes_spilled"]
                    ]
                    if i < 0:
                        continue
                    w.writerow(
                        [
                            mem,
                            i,
                            "default" if j == 0 else "disabled",
                            plan,
                            *[round(v, 3) for v in metrics],
                            rows,
                        ]
                    )
                    f.flush()
                    vals[j].append(metrics)
        print(
            mem,
            "median ms,peak MB,temp MB,spilled MB",
            [[round(st.median(x), 2) for x in zip(*values)] for values in vals.values()],
            flush=True,
        )
