"""Local qcx challenge for patch 21. No host time-zone rules are used."""
from argparse import ArgumentParser
from bisect import bisect_right
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess
import sys

p = ArgumentParser(description=__doc__)
p.add_argument("qcx", type=Path)
p.add_argument("out", type=Path)
args = p.parse_args()
exe, out = args.qcx.resolve(strict=True), args.out.resolve()
out.mkdir(parents=True, exist_ok=False)
import os
cache = Path(os.environ.get("CARGO_HOME", Path.home() / ".cargo"))
paths = list((cache / "registry/src").glob("*/chrono-tz-0.10.4/src/prebuilt/timezones.rs"))
if not paths:
    sys.exit("Set CARGO_HOME to the local cache with chrono-tz 0.10.4.")
table = paths[0]
assert sha256(table.read_bytes()).hexdigest() == "7d91787728ab990bf57334e3f9502d3ba0f744bd431608732f3fa48176b4ca72"
text = table.read_text()
names = dict(re.findall(r'Tz::(\w+) => "([^"]+)",', text))
DAY, WEEK = 86400, 604800
zones, census, brief, missing = {}, {}, [], []

# Intersect every exact half-open UTC interval with the weekly lattice
# arithmetically. No repeated zone queries and no assumptions about DST.
for key, body in re.findall(r"Tz::(\w+) => \{\n\s*const REST:(.*?)rest: REST", text, re.S):
    first, = re.findall(r"first: FixedTimespan \{\s*utc_offset: (-?\d+),\s*dst_offset: (-?\d+),", body)
    transitions = re.findall(r"\((-?\d+), FixedTimespan \{ utc_offset: (-?\d+), dst_offset: (-?\d+),", body)
    assert len(transitions) == body.count("FixedTimespan {") - 1, key
    times = [int(t) for t, _, _ in transitions]
    offsets = [sum(map(int, first))] + [int(base) + int(dst) for _, base, dst in transitions]
    zone = names[key]
    assert times == sorted(times) and zone not in zones
    zones[zone] = (times, offsets)
    observed = set()
    for lo, hi, v in zip([-10**18] + times, times + [10**18], offsets, strict=True):
        week = max(-9000, -(-lo // WEEK))
        hit = week < 7000 and week * WEEK < hi
        if hit:
            observed.add(v)
        if hi - lo < WEEK:
            brief.append([zone, lo, hi, hi - lo, v, hit])
    exact, sampled = [min(offsets), max(offsets)], [min(observed), max(observed)]
    census[zone] = dict(exact=exact, sampled=sampled, transitions=len(times))
    if sampled != exact:
        missing.append(zone)
assert len(zones) == len(names) == 597, (len(zones), len(names))
assert zones["Singapore"] == zones["Asia/Singapore"]
assert zones["US/Samoa"] == zones["Pacific/Samoa"] == zones["Pacific/Pago_Pago"]
assert zones["Kwajalein"] == zones["Pacific/Kwajalein"]
assert zones["Pacific/Apia"] != zones["US/Samoa"]
(out / "census.json").write_text(json.dumps(dict(source_sha256=sha256(table.read_bytes()).hexdigest(),
    zones=census, subweek=brief, missed_extrema=missing), indent=2) + "\n")
print("zones", len(zones), "subweek intervals", len(brief), "missed extrema", missing)
report = dict(qcx_sha256=sha256(exe.read_bytes()).hexdigest(), runs=[])
failures = len(missing)


def run(group, cases, batch=1, diagnostic=False):
    global failures
    base = out / group
    base.with_suffix(".sql").write_text("\n;;\n".join(q for _, q, _ in cases) + "\n")
    r = subprocess.run([exe, base.with_suffix(".sql"), str(batch), "1"], capture_output=True,
                       text=True, timeout=150)
    base.with_suffix(".out").write_text(r.stdout)
    base.with_suffix(".err").write_text(r.stderr)
    blocks = r.stdout.split("==\n")
    if len(blocks) != len(cases) + 1 or r.returncode or "panick" in r.stderr.lower():
        print("unexpected exit or block count", group, len(blocks), r.returncode)
        failures += 1
    records = []
    for i, (label, _, expected) in enumerate(cases):
        block = blocks[i] if i < len(blocks) - 1 else ""
        rows = [s.split("\t@")[0] for s in block.splitlines() if "\t@" in s]
        error = [s for s in block.splitlines() if s.startswith("# ERROR")]
        if expected is None:
            ok = not rows and len(error) == 1 and "Invalid window frame: start bound" in error[0]
        else:
            ok = not error and rows == expected
        records.append(dict(block=i+1, name=label, ok=ok, rows=rows, error=error, expected=expected))
    wrong = [v for v in records if not v["ok"]]
    if not diagnostic:
        failures += len(wrong)
    print(group, "checked", len(cases), "including", sum(q.startswith("@") for _, q, _ in cases),
          "registrations, differing", len(wrong))
    for v in wrong[:8]:
        print(v["block"], v["name"], v["error"][:1] or v["rows"][:5])
    report["runs"].append(dict(group=group, diagnostic=diagnostic, records=records))


def cast(zone, col):
    z = f'Some("{zone}")' if zone else "None"
    return f"""arrow_cast({col},'Timestamp(Second, {z})')"""


def one(zone, a, b):
    return f"""SELECT count(*) OVER (ORDER BY k RANGE BETWEEN INTERVAL '{a}' PRECEDING AND INTERVAL '{b}' PRECEDING) FROM (SELECT {cast(zone, 'x')} k FROM (VALUES (0)) v(x))"""


# These are tests of the stated spread-based planner criterion, not claims
# that every pair of extreme offsets can be seen two days apart.
bounds = []
for zone in sorted(zones):
    lo, hi = census[zone]["exact"]
    limit = 2 * DAY - (hi - lo)
    for delta, want in [(0, ["0"]), (-1, None)]:
        bounds.append((f"{zone} cutoff {delta:+d}", one(zone, f"{limit+delta} seconds", "2 days"), want))
for zone in ["+10:30", "-04:00", "UTC", "Etc/UTC", "US/Eastern", "Europe/Berlin", "Asia/Singapore"]:
    bounds.append((f"{zone} reversed days", one(zone, "1 day", "2 days"), None))
    bounds.append((f"{zone} identical days reversed seconds", one(zone, "1 day 3 seconds", "1 day 4 seconds"), None))
run("spread-contract", bounds, batch=32)


def civil(zone, instant, days):
    # Find every UTC preimage of the shifted wall clock. A fold chooses
    # the later instant, a gap keeps the prior offset, per the handoff.
    ts, off = zones[zone]
    wall = instant + off[bisect_right(ts, instant)] + days * DAY
    candidates = [wall - v for v in set(off) if off[bisect_right(ts, wall - v)] == v]
    if candidates:
        return max(candidates)
    for j, t in enumerate(ts):
        if t + off[j] <= wall < t + off[j+1]:
            return wall - off[j]
    raise AssertionError((zone, instant, days))


events = set()
for zone in ["Pacific/Apia", "Pacific/Kiritimati", "Kwajalein", "Pacific/Kwajalein",
             "Pacific/Fakaofo", "Pacific/Pago_Pago", "US/Samoa", "Pacific/Samoa",
             "Asia/Singapore", "Singapore", "Europe/Berlin", "US/Eastern", "America/New_York",
             "Asia/Kathmandu", "Australia/Lord_Howe", "Australia/LHI", "Pacific/Chatham",
             "NZ-CHAT", "Europe/Chisinau", "Europe/Tiraspol", "America/Boa_Vista"]:
    ts, off = zones[zone]
    changes = [(new - old, t) for t, old, new in zip(ts, off, off[1:]) if old != new]
    for jump, t in [min(changes), max(changes)]:
        events.add((zone, t))
for zone, lo, hi, *_ in brief:
    events.update([(zone, lo), (zone, hi)])

for endless, batch in [(1, 1), (0, 32)]:
    cases = []
    for zone, t in sorted(events):
        ts, off = zones[zone]
        j = bisect_right(ts, t)
        gap = off[j] - off[j-1]
        if not gap:
            continue
        # A half-hour past a switch. A civil day back can have length zero
        # in Apia, or 48 hours when an entire local day repeats.
        x = t + 1800
        elapsed = x - civil(zone, x, -1)
        assert elapsed >= 0
        far, near = ((0, elapsed), (1, 0)) if elapsed <= DAY else ((1, 0), (0, elapsed))
        intervals = [(far, near)]
        if gap == DAY:
            intervals.append(((1, 0), (2, 0)))
        def target(k, delta):
            days, secs = delta
            return civil(zone, k, -days) if days else k - secs
        def sql_offset(delta):
            days, secs = delta
            return f"INTERVAL '{days} days'" if days else f"INTERVAL '{secs} seconds'"
        points = [x - elapsed, t, x, t + DAY, x + DAY]
        times = [v + d for v in points for d in [-1, 0, 0, 1]]
        for direction in ["ASC", "DESC"]:
            keys = sorted(times, reverse=direction == "DESC")
            vals = ",".join(f"({i},{1 << i},{v})" for i, v in enumerate(keys))
            label = f"{zone} {t} jump {gap} {direction}"
            src = f"""@stream b {batch} {endless} k {direction} NULLS LAST | SELECT i,m,{cast(zone,'v')} k FROM (VALUES {vals}) a(i,m,v) ORDER BY i"""
            cases.append(("register " + label, src, []))
            for far, near in intervals:
                if direction == "ASC":
                    frame = f"{sql_offset(far)} PRECEDING AND {sql_offset(near)} PRECEDING"
                else:
                    frame = f"{sql_offset(near)} FOLLOWING AND {sql_offset(far)} FOLLOWING"
                q = f"""SELECT i,sum(m) OVER (ORDER BY k {direction} NULLS LAST RANGE BETWEEN {frame}) FROM b"""
                expected = []
                for i, k in enumerate(keys):
                    low, high = target(k, far), target(k, near)
                    mask = sum(1 << pos for pos, v in enumerate(keys) if low <= v <= high)
                    expected.append(f"{i}\t{mask or 'null'}")
                assert any(not v.endswith("null") for v in expected), (label, frame)
                cases.append((label + " " + frame, q, expected))
    run("infinite" if endless else "finite", cases, batch)

# A spread does not prove reachability. Report these separately. For
# example, Pago Pago repeated a day in 1892 but never skipped a whole day.
diag = []
for zone in [None, "UTC", "Etc/UTC", "+10:00", "Europe/Berlin", "Pacific/Apia",
             "US/Samoa", "Pacific/Samoa", "Pacific/Pago_Pago"]:
    for left, right in [("1 day", "2 days"), ("23 hours", "1 day"), ("1 day", "48 hours")]:
        diag.append((f"{zone} {left} vs {right}", one(zone, left, right), "record"))
# Keep actual outputs without assuming that every accepted pair is in error.
base = out / "diagnostic"
base.with_suffix(".sql").write_text("\n;;\n".join(q for _, q, _ in diag) + "\n")
r = subprocess.run([exe, base.with_suffix(".sql"), "1", "1"], capture_output=True, text=True, timeout=30)
base.with_suffix(".out").write_text(r.stdout)
base.with_suffix(".err").write_text(r.stderr)
blocks = r.stdout.split("==\n")
if len(blocks) != len(diag) + 1 or r.returncode or "panick" in r.stderr.lower():
    failures += 1
report["diagnostic"] = [{"name": v[0], "result": block.strip()} for v, block in zip(diag, blocks)]
report["failures"] = failures
(out / "results.json").write_text(json.dumps(report, indent=2) + "\n")
print("failures", failures, "diagnostic records", len(diag))
sys.exit(int(failures != 0))
