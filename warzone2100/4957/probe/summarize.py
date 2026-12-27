"""Check the integrity of a single probe run, then print a compact summary."""
import argparse
import json
from collections import Counter
from math import sqrt
from pathlib import Path

GOALS = {"left": [27, 55], "centre": [67, 37], "control": [65, 80], "right": [89, 40]}


OILS = {"left": [27, 56], "centre": [67, 38], "control": [60, 75], "right": [89, 41]}


def check(condition, msg):
    if not condition:
        raise ValueError(msg)


def read_records(log):
    records = []
    for number, line in enumerate(log.splitlines(), 1):
        if "WZ4957 {" in line:
            raw = line.split("WZ4957 ", 1)[1]
            try:
                record = json.JSONDecoder().raw_decode(raw)[0]
            except ValueError as exc:
                raise ValueError(f"bad marker at line {number}") from exc
            check(record["kind"] != "invalid", record.get("reason"))
            records.append(record)
    return records


def summarize(records):
    counts = Counter(r["kind"] for r in records)
    expected = Counter(start=2, edges=1, targets=4, grids=16, dispatch=4, end=4, stop=1)
    clear_gap = any(r.get("clearGap", False) for r in records if r["kind"] == "start")
    compare = any(r.get("compare") for r in records if r["kind"] == "start")
    build = any(r.get("build") for r in records if r["kind"] == "start")
    if compare:
        expected["paths"] = 4
    removed = []
    if clear_gap:
        expected["cleared"] = 1
        cleared = [r for r in records if r["kind"] == "cleared"]
        check(len(cleared) == 1, "missing gap verification")
        removed = cleared[0]["trees"]
        check(removed == [["TreeSnow1", 82, 46], ["TreeSnow2", 85, 48], ["TreeSnow3", 84, 41]],
              "unexpected tree clearance")
    check(counts == expected, f"incomplete or mixed runs: {dict(counts)}")
    edge, = [r for r in records if r["kind"] == "edges"]
    edges = {"zero_land": len(edge["zeroLand"]), "zero_hover": len(edge["zeroHover"]),
             "across": edge.get("across"), "across_labels": edge.get("acrossLabels"),
             "labels": edge["labels"], "connected": edge["connected"]}
    starts = {r["p"]: r for r in records if r["kind"] == "start"}
    check(set(starts) == {0, 1}, "missing player")
    check(all(r.get("clearGap", False) == clear_gap for r in starts.values()), "gap setting mismatch")
    check(starts[0]["rotation"] == starts[1]["rotation"], "rotation mismatch")
    check(all(r["build"] == build and r["compare"] == compare for r in starts.values()), "mode mismatch")
    totals = Counter()
    reports = []
    seen_goals = set()
    sites = None
    for tr in [r for r in records if r["kind"] == "targets"]:
        pid, ident = tr["p"], tr["id"]
        truck = [r for r in records if r["p"] == pid and r.get("id") == ident]
        check(Counter(r["kind"] for r in truck) == Counter(targets=1, grids=4, dispatch=1, end=1, paths=int(compare)),
              f"incomplete data for truck {ident}")
        order, = [r for r in truck if r["kind"] == "dispatch"]
        end, = [r for r in truck if r["kind"] == "end"]
        grids = {(x, y): grid for r in truck if r["kind"] == "grids" for x, y, grid in r["grids"]}
        check(len(grids) == 32 and all(len(g) == 9 and set(g) <= set("0123") for g in grids.values()),
              "each truck must query a 3 by 3 area around each of the 32 oils")
        if sites is None:
            sites = set(grids)
        check(sites == set(grids), "oil sites differ between trucks")
        distances = None
        if compare:
            paths, = [r for r in truck if r["kind"] == "paths"]
            check(paths["origin"] == tr["origin"], "different path origin")
            distances = dict(zip(GOALS, paths["distances"], strict=True))
            for target, (closed, opened) in distances.items():
                check((closed is not None) == (target == "control" or (target == "right" and clear_gap)),
                      f"unexpected path without destruction for {target}")
                check((opened is not None) == (target in ("control", "right")),
                      f"unexpected path with destruction for {target}")
        answers = dict(zip(GOALS, tr["answers"], strict=True))
        oil_answers = {xy: int(grid[4]) for xy, grid in sorted(grids.items())}
        oil_exceptions = [[x, y, answer] for (x, y), answer in oil_answers.items() if answer != 3]
        for label, (x, y) in GOALS.items():
            if label != "control":
                check((x, y + 1) in grids, f"oil resource missing south of {label}")
            if (x, y + 1) in grids:
                check(answers[label] == int(grids[x, y + 1][1]), f"inconsistent north oil check for {label}")
        totals.update("".join(grids.values()))
        name = end["goal"]["name"]
        check(order["goal"] == end["goal"] and [end["goal"]["x"], end["goal"]["y"]] == GOALS[name],
              f"changed goal for truck {ident}")
        site = (OILS if build else GOALS)[name]
        check(site == order["site"] == end["site"], "incorrect order coordinates")
        before = oil_answers[tuple(site)] if build else answers[name]
        check(before == order["answer"] == end["answer"], "pre-dispatch answer changed")
        check(end["origin"] == tr["origin"] and tr["prop"] == end["prop"] == "wheeled01", "start changed")
        check(order["issued"] is end["issued"] is True, "order request failed")
        check(end["t"] - order["t"] >= starts[pid]["duration"], "run ended early")
        check(not end["lost"], "lost construction truck")
        seen_goals.add(name)
        reports.append({"player": pid, "truck": ident, "origin": tr["origin"], "goal": name,
                        "oils_both_true": len(grids) - len(oil_exceptions), "oil_exceptions": oil_exceptions,
                        "answers": answers, "issued": order["issued"], "site": site,
                        "observed_order": end["active"] is not None, "departed": end["departed"] is not None,
                        "built": end.get("built"), "paths": distances,
                        "closest": end["near"][:2], "min_tiles": round(sqrt(end["d2"]), 3),
                        "exact": end["arrive"] is not None, "end": end["end"], "last_order": end["order"]})
    check(seen_goals == set(GOALS), "not all four targets received a truck")
    return {"rotation": starts[0]["rotation"], "duration_ms": starts[0]["duration"], "removed": removed,
            "edges": edges, "build": build,
            "grid_queries": sum(totals.values()), "grid_answers": dict(sorted(totals.items())),
            "trucks": sorted(reports, key=lambda r: list(GOALS).index(r["goal"]))}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--expect-fixed", action="store_true",
                        help="require correct static oil connectivity and interior edge labels")
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    try:
        result = summarize(read_records(args.log.read_text(encoding="utf-8", errors="replace")))
        print(json.dumps(result, indent=2))
        if args.expect_fixed:
            check(result["edges"]["connected"] is False, "wheeled tiles (94,49) and (94,79) must be separate")
            check(result["edges"]["across"] is False, "wheeled tiles (94,49) and (52,94) must be separate")
            check(result["edges"]["zero_land"] == result["edges"]["zero_hover"] == 0,
                  "unlabelled passable terrain in the playable interior")
            for tr in result["trucks"]:
                if tr["goal"] in ("left", "centre"):
                    check(not tr["observed_order"] and not tr["departed"], "truck pursued blocked site")
                if result["build"] and result["duration_ms"] >= 180000:
                    wanted = tr["goal"] == "control" or (tr["goal"] == "right" and bool(result["removed"]))
                    check(tr["built"] is wanted, f"unexpected derrick result at {tr['goal']}")
                check(tr["answers"] == {"left": 0, "centre": 0, "control": 3, "right": 3},
                      f"unexpected static target answers for truck {tr['truck']}")
                check(tr["oil_exceptions"] == [[27, 56, 0], [67, 38, 0]],
                      f"unexpected static oil answers for truck {tr['truck']}")
    except (ValueError, KeyError) as err:
        parser.error(str(err))
