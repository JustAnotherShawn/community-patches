"""Persist one exceptional row. Reopen without overriding the query worker count or optimizers."""

import duckdb, os, subprocess, tempfile, re, sys
from pathlib import Path

assert duckdb.__version__ == "2.0.1"
with tempfile.TemporaryDirectory(dir=".") as tmp:
    folder = Path(tmp).resolve()
    path = folder / "cold.db"
    with duckdb.connect() as c:
        k = int(c.execute("select current_setting('threads')").fetchone()[0])
    if k > 10:
        raise SystemExit("Fixture capped at 10 default threads to bound local resources.")
    n = 40 * k * 122880
    off = int(n * 0.007) + 1
    print("input", n, "offset", off, "expected", off - 1, flush=True)
    with duckdb.connect(
        str(path),
        config={"threads": 1, "memory_limit": "1200MB", "temp_directory": str(folder / "tmp")},
    ) as c:
        c.execute(
            f"""CREATE TABLE t AS SELECT i::INT b, IF(i={n-1},'aaaaaaaaaaaaAxxx','aaaaaaaaaaaaBxxx') a FROM range({n}) r(i)"""
        )
        c.execute("CHECKPOINT")
    query = f"SELECT b FROM t ORDER BY a,b LIMIT 1 OFFSET {off};"
    print("file size", path.stat().st_size, flush=True)
    with duckdb.connect(
        str(path),
        read_only=True,
        config={"memory_limit": "1500MB", "temp_directory": str(folder / "tmp")},
    ) as c:
        settings = c.execute(
            "select current_setting('threads'), current_setting('disabled_optimizers')"
        ).fetchone()
        print("query defaults", settings, flush=True)
        assert settings == (k, "")
        print(
            "stored counts",
            c.execute(
                "select count(*),count(*) filter (where a='aaaaaaaaaaaaAxxx'),max(b) filter (where a='aaaaaaaaaaaaAxxx') from t"
            ).fetchone(),
            flush=True,
        )
        for disable in ["", "partitioned_execution"]:
            c.execute("SET disabled_optimizers='" + disable + "'")
            plan = c.execute("EXPLAIN " + query).fetchone()[1]
            ids = [c.execute(query).fetchone()[0] for _ in range(2)]
            print(
                "release wheel",
                disable or "default",
                "split" if "union" in plan.lower() else "whole",
                ids,
                flush=True,
            )
            if disable:
                assert ids == [off - 1, off - 1]
    for label, exe in zip(["stock", "patched"], sys.argv[1:3]):
        sql = f"""SET memory_limit='1500MB';
SELECT current_setting('threads'),current_setting('disabled_optimizers');
{query}
EXPLAIN {query}"""
        ret = subprocess.run(
            [
                str(Path(exe).resolve()),
                "-bail",
                "-csv",
                "-noheader",
                "-batch",
                "-readonly",
                str(path),
            ],
            input=sql,
            capture_output=True,
            text=True,
            cwd=tmp,
            env=dict(os.environ, HOME=str(folder), CFFIXED_USER_HOME=str(folder)),
            timeout=160,
        )
        if ret.returncode:
            raise RuntimeError(ret.stderr[:500])
        settings, result, plan = ret.stdout.strip().split("\n", 2)
        print(
            "compiled",
            label,
            "settings",
            settings,
            "split" if re.search(r"\bunion\b", plan, re.I) else "whole",
            int(result),
            flush=True,
        )
        if label == "patched":
            assert int(result) == off - 1
