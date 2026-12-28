"""Independently check calendar components mixed with ±(2^63−1) elapsed ns."""
import argparse
import calendar
from datetime import datetime, timedelta
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("qcx", type=Path)
p.add_argument("out", type=Path)
args = p.parse_args()
exe, out = args.qcx.resolve(strict=True), args.out.resolve()
out.mkdir(parents=True, exist_ok=False)
here = Path(__file__).resolve().parent
summary = dict(sha256=sha256(exe.read_bytes()).hexdigest(), cases=[])
errors = 0
NS = 10**9
MAX = 2**63 - 1
epoch = datetime(1970, 1, 1)


def seconds(t):
    return calendar.timegm(t.timetuple())


def offset(t, local=False):
    # The first and last Melbourne records in chrono-tz 0.10.4 extend
    # indefinitely. The only other year our calendar shifts use is 2025.
    if t.year < 1800:
        return 34792
    if t.year > 2200:
        return 39600
    assert t.year == 2025, t
    if local:
        # Use UTC+10 for the second April 02:xx and the skipped October 02:xx.
        winter = datetime(2025, 4, 6, 2) <= t < datetime(2025, 10, 5, 3)
    else:
        winter = datetime(2025, 4, 5, 16) <= t < datetime(2025, 10, 4, 16)
    return 36000 if winter else 39600


def shift(t, months, days, nanos):
    # Keep exact nanoseconds. Never round the boundary to a timestamp,
    # and never convert a chunk of elapsed time to a civil day.
    s, sub = divmod(t, NS)
    utc = epoch + timedelta(seconds=s)
    for m, d in ((months, 0), (0, days)):
        if m == d == 0:
            continue
        wall = utc + timedelta(seconds=offset(utc))
        y, z = divmod(wall.year * 12 + wall.month - 1 + m, 12)
        day = min(wall.day, calendar.monthrange(y, z + 1)[1])
        target = wall.replace(year=y, month=z + 1, day=day) + timedelta(days=d)
        utc = target - timedelta(seconds=offset(target, local=True))
    return seconds(utc) * NS + sub + nanos


def run(group, cases, batch):
    global errors
    base = out / group
    base.with_suffix(".sql").write_text("\n;;\n".join(q.strip() for _, q, _ in cases) + "\n")
    r = subprocess.run([exe, base.with_suffix(".sql"), str(batch), "1"],
                       text=True, capture_output=True, timeout=90)
    base.with_suffix(".out").write_text(r.stdout)
    base.with_suffix(".err").write_text(r.stderr)
    blocks = r.stdout.split("==\n")
    if len(blocks) != len(cases) + 1 or r.returncode or "panick" in r.stderr.lower():
        print("unexpected exit or block count", group, r.returncode, len(blocks))
        errors += 1
    for idx, (name, _, expected) in enumerate(cases):
        block = blocks[idx] if idx < len(blocks) - 1 else ""
        actual = [s.split("\t@")[0] for s in block.splitlines() if "\t@" in s]
        ok = "# ERROR" not in block and actual == expected
        if not ok:
            errors += 1
            if errors < 7:
                print("CHECK", group, idx + 1, name, expected, block[:220])
        summary["cases"].append(dict(group=group, block=idx + 1, name=name,
                                     expected=expected, actual=actual, ok=ok))


source = (here / "mixed.sql").read_text()
original = source.strip().split("\n;;\n")
assert len(original) == 2
run("original", [("positive", original[0], ["0"] * 4),
                 ("negative", original[1], ["2", "2", "0", "0"])], 1)

# At the first anchor the next day ends daylight saving, at the second it
# starts. At 02:30 the target clock is repeated or skipped. Noon also tests
# genuine 25 h and 23 h shifts. The day before each anchor catches a spurious
# 24-hour carry crossing the change after the true calendar step.
for unit, tick in [("Second", NS), ("Millisecond", 10**6), ("Microsecond", 1000)]:
    for batch, endless in [(1, 1), (32, 0)]:
        cases = []
        for month, day in [(4, 5), (10, 4)]:
            for months, days in [(0, 1), (0, -1), (1, -1), (-1, 1)]:
                for sign in [1, -1]:
                    ns = sign * MAX
                    for op in [1, -1]:
                        anchor = datetime(2025, month, day, 12)
                        walls = [anchor - timedelta(days=1), anchor.replace(hour=2, minute=30),
                                 anchor, anchor + timedelta(days=2)]
                        instants = [(seconds(t) - offset(t, local=True)) * NS + 7 * tick for t in walls]
                        target = lambda t: shift(t, op * months, op * days, op * ns)
                        keys = list(instants)
                        for t in instants:
                            floor = target(t) // tick * tick
                            keys.extend([floor - tick, floor, floor + tick, floor + tick, floor + 2*tick])
                        assert len(keys) < 63 and max(keys) - min(keys) < 295 * 365 * 86400 * NS
                        for direction, step in [("ASC", 1), ("DESC", -1)]:
                            ordered = sorted(keys, reverse=step < 0)
                            keyword = "FOLLOWING" if op == step else "PRECEDING"
                            desc = f"{month} {months}m {days}d {'+' if sign > 0 else '-'}max {keyword} {direction}"
                            values = ",".join(f"({i},{1 << i},{x // tick})" for i, x in enumerate(ordered))
                            src = f"""@stream b {batch} {endless} t {direction} NULLS LAST | SELECT i,bit,arrow_cast(x,'Timestamp({unit}, Some("Australia/Melbourne"))') AS t FROM (VALUES {values}) v(i,bit,x) ORDER BY i"""
                            cases.append(("register " + desc, src, []))
                            delta = f"INTERVAL '{months} months {days} days {ns} nanoseconds' {keyword}"
                            for start in [True, False]:
                                # A finite upper limit beyond the entire timeline permits
                                # execution on a declared-unbounded input as well.
                                bounds = (f"{delta} AND INTERVAL '300 years' FOLLOWING" if start
                                          else f"UNBOUNDED PRECEDING AND {delta}")
                                q = f"SELECT i, SUM(bit) OVER (ORDER BY t {direction} NULLS LAST RANGE BETWEEN {bounds}) AS m FROM b"
                                expected = []
                                for i, x in enumerate(ordered):
                                    edge = target(x)
                                    mask = sum(1 << j for j, y in enumerate(ordered)
                                               if (y - edge) * step * (1 if start else -1) >= 0)
                                    expected.append(f"{i}\t{mask or 'null'}")
                                wide = start == (op * step * sign > 0)
                                label = ("wide" if wide else "control") + (" start " if start else " end ") + desc
                                cases.append((label, q, expected))
        run(f"{unit}-{batch}", cases, batch)
for prefix in ["register", "control", "wide", "positive", "negative"]:
    checks = [v for v in summary["cases"] if v["name"].startswith(prefix)]
    print(prefix, "checked", len(checks), "failed", sum(not v["ok"] for v in checks))
summary["failures"] = errors
(out / "results.json").write_text(json.dumps(summary, indent=2) + "\n")
sys.exit(int(errors != 0))
