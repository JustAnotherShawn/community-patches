"""qcx FILE BATCH 1. Compare exact counts across clock limits and 675 Gregorian cycles."""
from argparse import ArgumentParser
from calendar import timegm
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys

here = Path(__file__).resolve().parent
p = ArgumentParser(description=__doc__)
p.add_argument("qcx", type=Path)
p.add_argument("out", type=Path)
a = p.parse_args()
exe, out = a.qcx.resolve(strict=True), a.out.resolve()
out.mkdir(parents=True, exist_ok=False)
summary = dict(qcx_sha256=sha256(exe.read_bytes()).hexdigest(), cases=[])
bad = 0


def check(name, sql, expected, batch=1):
    global bad
    path = out / (name + ".sql")
    path.write_text(sql)
    r = subprocess.run([exe, path, str(batch), "1"], capture_output=True, text=True, timeout=25)
    path.with_suffix(".out").write_text(r.stdout)
    path.with_suffix(".err").write_text(r.stderr)
    errors = [s for s in r.stdout.splitlines() if s.startswith("# ERROR")]
    rows = [s.split("\t@")[0].split("\t") for s in r.stdout.splitlines() if "\t@" in s]
    expected = [list(map(str, row)) for row in expected]
    ok = (not errors and r.returncode == 0 and "panick" not in r.stderr.lower()
          and r.stdout.count("==\n") == len(sql.strip().split("\n;;\n")) and rows == expected)
    summary["cases"].append(dict(case=name, ok=ok, batch=batch, rc=r.returncode,
                                 expected=expected, rows=rows, errors=errors))
    if not ok:
        bad += 1
        print(name, "rc", r.returncode, errors[:1] or [next(((x, y) for x, y in zip(rows, expected) if x != y), len(rows))])


following = [(1, 2), (2, 1)]
preceding = [(1, 1), (2, 2)]
for name, counts in [("high-month", following), ("low-day", preceding),
                     ("boundary-control", following + preceding)]:
    sql = (here / (name + ".sql")).read_text()
    for stream in [0, 1]:
        check(name + "-" + str(stream), sql.replace("@stream s 1 1 ", f"@stream s 1 {stream} "), counts)

sql = (here / "berlin.sql").read_text()
check("berlin-original", sql, [(1, 1, 2), (2, 2, 1), (3, 1, 2), (4, 2, 1), (1, 1), (2, 2), (3, 3)])

# 270000 years is 675 whole Gregorian cycles. Dates and leap days repeat
# exactly, irrespective of the year numbering convention. Berlin's first
# and last chrono-tz 0.10.4 records use LMT (+3208 s) and CET (+3600 s).
# At the autumn fold *both* UTC occurrences map to the same local clock.
# A long jump back to that clock lands on the second one. At the spring gap
# local 02:30 maps forward to 03:30. Keep the actual 03:30 local date when
# jumping back out, so this is deliberately not an inverse transition.
us = 1_000_000
cycle_days = 675 * 146097
jump = cycle_days * 86400 * us
for season, month, day, hour, offsets, extra in [
    ("winter", 1, 10, 12, [3600], 0),
    ("summer", 7, 10, 12, [7200], 0),
    ("fold", 10, 26, 2, [7200, 3600], 0),
    ("gap", 3, 30, 2, [3600], 3600),
]:
    local = timegm((2025, month, day, hour, 30, 0)) * us + 123456
    old, future = local - 3208 * us - jump, local - 3600 * us + jump
    middle = [local - off * us for off in offsets]
    # Every triple straddles the inclusive edge by a single microsecond.
    samples = []
    for center, left, right in [
        (old, old - jump, middle[-1]),
        *((v, old + extra * us, future + extra * us) for v in middle),
        (future, middle[-1], future + jump),
    ]:
        samples.extend((center + d, left + d, right + d) for d in [-1, 0, 1])
    for direction in ["ASC", "DESC"]:
        keys = sorted(samples, reverse=direction == "DESC")
        values = ",".join(f"({i},{t})" for i, (t, _, _) in enumerate(keys, 1))
        expected = []
        for i, (t, left, right) in enumerate(keys, 1):
            back = sum(left <= x <= t for x, _, _ in keys)
            ahead = sum(t <= x <= right for x, _, _ in keys)
            expected.append((i, back, ahead) if direction == "ASC" else (i, ahead, back))
        for unit, interval in [("y", "270000 years"), ("d", f"{cycle_days} days")]:
            for batch, stream in [(1, 1), (32, 0)]:
                q = f"""@stream b {batch} {stream} t {direction} NULLS LAST | SELECT i,arrow_cast(arrow_cast(u,'Timestamp(Microsecond, Some("UTC"))'),'Timestamp(Microsecond, Some("Europe/Berlin"))') t FROM (VALUES {values}) v(i,u) ORDER BY i
;;
SELECT i,
count(*) OVER (ORDER BY t {direction} NULLS LAST RANGE BETWEEN INTERVAL '{interval}' PRECEDING AND CURRENT ROW),
count(*) OVER (ORDER BY t {direction} NULLS LAST RANGE BETWEEN CURRENT ROW AND INTERVAL '{interval}' FOLLOWING)
FROM b
"""
                check(f"{season}-{direction}-{unit}-{batch}", q, expected, batch)

(out / "results.json").write_text(json.dumps(summary, indent=2) + "\n")
print("cases", len(summary["cases"]), "expected rows", sum(len(c["expected"]) for c in summary["cases"]), "failed", bad)
sys.exit(int(bad > 0))
