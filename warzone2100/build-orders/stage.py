"""Prepare a temporary, offline Roughness construction test."""

import argparse
import json
import zipfile
from pathlib import Path

here = Path(__file__).resolve().parent
# Truck rows are [player, dx, dy, request delay in ms, optional order].
# A 99 s delay keeps an idle helper uncommanded throughout the test.
scenarios = {
    "switch": dict(trucks=[[0, -1, 0, 0]], switchAt=3500, end=40000),
    "switchfast": dict(trucks=[[0, -1, 0, 0]], switchAt=1600, end=40000),
    "idle": [[0, -1, 0, 0], [0, 1, 0, 99000]],
    "far": [[0, -1, 0, 0], [0, 6, 0, 99000]],
    "five": [[0, -1, 0, 0], [0, 5, 0, 99000]],
    "diagonal": [[0, 1, 1, 0]],
    "three": [[0, -1, 0, 0], [0, 1, 0, 0], [0, 1, 1, 0]],
    "eight": [[0, x, y, 0] for x in range(-1, 2) for y in range(-1, 2) if x or y],
    "repeat": dict(trucks=[[0, -1, 0, 0]], repeat=100, end=35000),
    "repeat200": dict(trucks=[[0, -1, 0, 0]], repeat=200, end=35000),
    "repeat500": dict(trucks=[[0, -1, 0, 0]], repeat=500, end=35000),
    "repeat1000": dict(trucks=[[0, -1, 0, 0]], repeat=1000, end=35000),
    "rehelp": dict(trucks=[[0, -1, 0, 0]], repeat=100, repeatHelp=True, end=35000),
    "reliefidle": dict(trucks=[[0, -1, 0, 0], [0, 1, 0, 99000]], drop=True),
    "solo": [[0, -1, 0, 0]],
    "two": [[0, -1, 0, 0], [0, 1, 0, 0]],
    "four": [[0, -1, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [0, 0, -1, 0]],
    "late": [[0, -1, 0, 0], [0, 1, 0, 3000]],
    "helper": [[0, -1, 0, 0], [0, 1, 0, 3000, "help"]],
    "duel": [[0, -1, 0, 0], [1, 1, 0, 0]],
    "mirror": [[1, -1, 0, 0], [0, 1, 0, 0]],
    "reverse": [[1, 1, 0, 0], [0, -1, 0, 0]],
    "second": [[0, -1, 0, 1500], [1, 1, 0, 0]],
    "first": [[0, -1, 0, 0], [1, 1, 0, 1500]],
    "near": [[0, -5, 0, 0], [1, 1, 0, 500]],
    "ally": dict(trucks=[[0, -1, 0, 0], [1, 1, 0, 0]], allied=True),
    "lost": dict(trucks=[[0, -1, 0, 0]], drop=True, end=40000),
    "relief": dict(trucks=[[0, -1, 0, 0], [0, 1, 0, 6000]], drop=True),
    "rival": dict(trucks=[[0, -1, 0, 0], [1, 1, 0, 6000]], drop=True, end=40000),
    "pair": dict(trucks=[[0, -1, 0, 0], [0, 1, 0, 0]], drop=True),
}


def stage(dest, name):
    case = scenarios[name]
    if isinstance(case, list):
        case = dict(trucks=case)
    dest.mkdir(parents=True, exist_ok=False)
    (dest / "tests").mkdir()
    mods = dest / "mods/4.7.0/multiplay"
    mods.mkdir(parents=True)
    ai = Path("multiplay/skirmish/reach4957.js")
    js = (here / ai).read_text().replace("__CASE__", json.dumps(case))
    (dest / "tests" / ai.name).write_text(js)
    (dest / "tests/reach4957.json").write_bytes((here / "reach4957.json").read_bytes())
    with zipfile.ZipFile(mods / "Reach4957.wz", "x", zipfile.ZIP_DEFLATED) as z:
        z.writestr(ai.as_posix(), js)
        z.write(here / ai.with_suffix(".json"), ai.with_suffix(".json").as_posix())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("new_config", type=Path)
    parser.add_argument("scenario", choices=scenarios)
    args = parser.parse_args()
    stage(args.new_config.resolve(), args.scenario)
