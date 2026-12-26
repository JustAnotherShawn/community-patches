"""Check reports, the entire output, and plan selection using fresh local DuckDB CLIs."""

from pathlib import Path
import subprocess, sys, os, tempfile, re

exe = Path(sys.argv[1]).resolve()
n = 4_792_321


def run(sql):
    with tempfile.TemporaryDirectory() as directory:
        cp = subprocess.run(
            [str(exe), "-batch", "-bail", "-csv", "-noheader", ":memory:"],
            input="SET threads=1; SET memory_limit='1200MB';\n" + sql,
            env=dict(os.environ, HOME=directory, CFFIXED_USER_HOME=directory),
            cwd=directory,
            capture_output=True,
            text=True,
            timeout=180,
        )
        if cp.returncode or "Error:" in cp.stderr:
            raise RuntimeError(cp.stderr[:800])
        return cp.stdout.strip()


def emit(k, v):
    print(k, v, flush=True)


sql = Path(__file__).with_name("reproduce.sql").read_text()
res = run(sql)
emit("adjacent pages", res.splitlines()[:2])
emit(
    "original first 5",
    run(
        """
SET disabled_optimizers='top_n';
CREATE TEMP TABLE t AS SELECT i::INTEGER b, 'aaaaaaaaaaaa' || printf('%010d',5000000 - i::BIGINT) a FROM range(5000000) r(i);
SELECT a,b FROM t ORDER BY a,b LIMIT 5;
"""
    ).splitlines(),
)
# Compare emitted row IDs at every sorted position, in order, without LIMIT or an outer aggregate.
for case, low, high in [
    ("12 common bytes", "aaaaaaaaaaaaAxxx", "aaaaaaaaaaaaBxxx"),
    ("11 common bytes", "aaaaaaaaaaaAxxxx", "aaaaaaaaaaaBxxxx"),
    ("12 bytes vs longer", "aaaaaaaaaaaa", "aaaaaaaaaaaaBxxx"),
    ("shared UTF-8", "ééééééAxxx", "ééééééBxxx"),
]:
    sql = f"CREATE TABLE t AS SELECT i::INTEGER b, IF(i={n-1},'{low}','{high}') a FROM range({n}) r(i);"
    rows = run(sql + "SELECT b FROM t ORDER BY a,b;").splitlines()
    assert len(rows) == n
    wrong = sum(int(v) != ((j - 1) % n) for j, v in enumerate(rows))
    emit(case, f"ordered {len(rows)} IDs, misplaced {wrong}, first {rows[0]}, last {rows[-1]}")
# A successful correction should retain useful split plans if the leading key is a true constant.
for name, expression in [
    ("numeric constant", "42.0::DOUBLE"),
    ("short string constant", "'fixed'"),
    ("12-byte constant", "'aaaaaaaaaaaa'"),
    ("16-byte constant", "'aaaaaaaaaaaaBxxx'"),
    ("different prefixes", "if(i=4792320,'aaaaaaaaaaaAxxxx','aaaaaaaaaaaBxxxx')"),
    ("common prefixes", "if(i=4792320,'aaaaaaaaaaaaAxxx','aaaaaaaaaaaaBxxx')"),
]:
    sql = f"CREATE TABLE t AS SELECT i::INTEGER b, {expression} a FROM range({n}) r(i); EXPLAIN SELECT a,b FROM t ORDER BY a,b;"
    emit(name, "UNION" if re.search(r"\bUNION\b", run(sql), re.I) else "unsplit")
