"""Verify the native skirmish markers in one run's captured stderr."""
import argparse
import json
from pathlib import Path

BOTS = ("cobra", "nexus", "semperfi")
OIL = {(4, 8), (8, 4)}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def verify(path, patched):
    records = [json.loads(line.split("OILCHECK ", 1)[1]) for line in path.read_text(
        encoding="utf-8", errors="replace").splitlines() if "OILCHECK {" in line]
    require(records and records[0]["stage"] == "fixture" and records[-1]["stage"] == "end", "incomplete log")
    fixture, end = records[0], records[-1]
    bot = fixture["dispatch"]
    require(bot is None or bot in BOTS, "unknown dispatch mode")
    require(fixture["width"] == 128 and {tuple(xy) for xy in fixture["sites"]} == OIL, "wrong oil sites")
    trucks = fixture["trucks"]
    require(len(trucks) == 2 and {tuple(t[1:3]) for t in trucks} == {(9, 7), (10, 7)}, "wrong trucks")
    require(all(t[3:] == [100, [True, True]] for t in trucks), "expected healthy trucks able to reach both sites")
    ids = {t[0] for t in trucks}
    expected_keys = {"oil1028", "oil520"} if patched else {"oil4096"}
    pairs = {(r["stage"], r["bot"]): r for r in records[1:-1]}
    require(len(pairs) == len(records) - 2 == 12 + int(bot == "cobra"), "missing or repeated phases")
    for name in BOTS:
        for phase, time in [("initial", 0), ("repeat", 0), ("early", 49900), ("expiry", 50000)]:
            row = pairs[phase, name]
            orders = row["orders"].copy()
            require(row["ms"] == time and set(row["keys"]) == expected_keys, f"{name} {phase} time or keys")
            if phase in ("repeat", "early"):
                require(not orders, f"{name} sent a duplicate order at {time} ms")
                continue
            active = phase == "expiry" and name == bot
            if active and bot == "cobra":
                second = pairs["second", "cobra"]
                require(second["ms"] == 51000 and len(orders) == 1, "Cobra dispatch timing")
                orders.extend(second["orders"])
            count = 2 if patched else 1
            require(len(orders) == count and len({o[0] for o in orders} & ids) == count, f"{name} truck count")
            destinations = {tuple(o[1:3]) for o in orders}
            require(destinations <= OIL and len(destinations) == count, f"{name} duplicate target")
            require(all(o[3] is (True if active else None) for o in orders), f"{name} dispatch result")
    sent = [o for row in pairs.values() for o in row["orders"] if o[3] is True]
    require({tuple(o[1:3]) for o in sent} == {tuple(pos) for pos in end["built"]}, "unfinished derrick")
    require(end["ms"] == (95000 if bot else 50500), "unexpected run length")
    return {"variant": "patched" if patched else "stock", "dispatch": bot, "reachable_pairs": 4,
            "cooldown_keys": sorted(expected_keys), "orders": sent, "built": sorted(end["built"])}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--patched", action="store_true")
    args = parser.parse_args()
    try:
        print(json.dumps(verify(args.output, args.patched)))
    except (ValueError, KeyError) as exc:
        parser.error(str(exc))
