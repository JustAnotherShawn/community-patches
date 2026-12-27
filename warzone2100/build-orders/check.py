"""Summarize a single offline oil race. See README for the test conditions."""

import argparse
import json
from pathlib import Path
from stage import scenarios


def require(condition, message):
    if not condition:
        raise ValueError(message)


def summarize(path, case):
    raw = path.read_text(encoding="utf-8", errors="replace")
    records = [
        json.JSONDecoder().raw_decode(line.split("WZRACE ", 1)[1])[0]
        for line in raw.splitlines()
        if "WZRACE {" in line
    ]

    def events(name):
        return [r for r in records if r["event"] == name]

    require(not events("invalid"), f"test setup failed {events('invalid')}")
    (setup,) = events("setup")
    (end,) = events("end")
    spec = scenarios[case]
    spec = spec if isinstance(spec, dict) else {"trucks": spec}
    require(setup["v"]["scenario"] == spec, "wrong scenario")
    require(end["t"] >= spec.get("end", 20000), "incomplete run")
    requests = events("request")
    require(requests and all(r["v"]["ok"] for r in requests), "request failed")
    require(
        len(events("drop")) == int(bool(spec.get("drop"))) and all(r["v"]["ok"] for r in events("drop")),
        "lost builder control failed",
    )
    require(
        len(events("switch")) == int("switchAt" in spec)
        and all(r["v"]["requested"] for r in events("switch")),
        "redirect failed",
    )
    changes = events("change")
    require(changes[0]["v"]["oil"], "no initial oil")
    require(all(len(r["v"]["s"]) <= 1 for r in changes), "simultaneous foundations")
    frames = [r for r in changes if r["v"]["s"]]
    first = frames[0]["t"] if frames else None
    done = [r for r in frames if r["v"]["s"][0][2] == setup["v"]["status"]]
    result = end["v"]
    elapsed = done[0]["t"] - first if done else None
    return dict(
        case=case,
        requests=len(requests),
        foundations=len({r["v"]["s"][0][1] for r in frames}),
        owner=result["s"][0][0] if result["s"] else None,
        elapsed_ms=elapsed,
        oil_returned=bool(first and result["oil"]),
        second_built=result.get("secondBuilt"),
    )


def verify(row):
    name = row["case"]
    if name in ("switchfast", "switch"):
        require(row["second_built"] is True, "changed target was lost")
        return
    if name in ("lost", "rival"):
        require(row["oil_returned"] and row["owner"] is None, "expected oil to reappear")
        return
    winner = int(name in ("near", "second"))
    require(
        row["foundations"] == 1 and row["owner"] == winner and row["elapsed_ms"] is not None,
        "missing, replaced or wrongly owned derrick",
    )
    if name in ("repeat", "repeat200", "repeat500", "repeat1000", "rehelp"):
        require(row["requests"] > 1 and row["elapsed_ms"] == 10000, "repeat disrupted active work")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("scenario", choices=scenarios)
    parser.add_argument("log", type=Path)
    parser.add_argument("--expect-fixed", action="store_true")
    args = parser.parse_args()
    result = summarize(args.log, args.scenario)
    print(json.dumps(result, indent=2))
    if args.expect_fixed:
        verify(result)
