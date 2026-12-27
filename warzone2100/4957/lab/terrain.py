"""Independent static wheeled-terrain check for Warzone 2100 #4957.

Run: python3 terrain.py /path/to/warzone2100 [--all]
Reads the original 4.7.0 v10 map, v8 terrain table and keyed JSON objects.
No engine calls, endpoint adjustment, buildings, scroll limits or unit collisions.
The optional tree experiment treats each tree as one blocked tile only.
"""

import argparse
import json
import struct
from pathlib import Path

CARDINAL = ((1, 0), (-1, 0), (0, 1), (0, -1))
DIAGONAL = ((1, 1), (1, -1), (-1, 1), (-1, -1))
PROBES = ((65, 80), (27, 55), (67, 37), (89, 40))  # control, left, centre, right
SITES = ((27, 56), (67, 38), (89, 41))  # actual OilResource positions


def require(ok, message):
    if not ok:
        raise ValueError(message)


def load(folder):
    data = (folder / "game.map").read_bytes()
    table = (folder / "ttypes.ttp").read_bytes()
    magic, version, width, height = struct.unpack_from("<4sIII", data)
    tag, fmt, count = struct.unpack_from("<4sII", table)
    require((magic, version, tag, fmt) == (b"map ", 10, b"ttyp", 8),
            f"{folder.name}: expected map v10 and ttyp v8")
    types = struct.unpack(f"<{count}H", table[12:])
    require(len(data) >= 16 + width * height * 3, f"{folder.name}: short tile array")
    land = set()
    for y in range(1, height - 1):
        for x in range(1, width - 1):
            texture, = struct.unpack_from("<H", data, 16 + 3 * (y * width + x))
            if types[texture & 0x1FF] not in (7, 8):  # exclude water and cliffs
                land.add((x, y))

    def objects(name):
        return json.loads((folder / name).read_text(encoding="utf-8")).values()

    def tile(obj):
        x, y = obj["position"][:2]
        return x // 128, y // 128

    trucks = [tile(d) for d in objects("droid.json")
              if d["template"] in ("ConstructionDroid", "ConstructorDroid")]
    features = objects("feature.json")
    oil = {tile(f) for f in features if f["name"] == "OilResource"}
    trees = {tile(f) for f in features if f["name"].startswith("Tree")}
    require(trucks and oil and (set(trucks) | oil) <= land, f"{folder.name}: check endpoints")
    return land, trucks, oil, trees


def components(land, mode):
    steps = CARDINAL if mode == "cardinal" else CARDINAL + DIAGONAL
    labels = {}
    for start in sorted(land):
        if start in labels:
            continue
        labels[start] = start
        stack = [start]
        while stack:
            x, y = stack.pop()
            for dx, dy in steps:
                dest = x + dx, y + dy
                if dest not in land or dest in labels:
                    continue
                if mode == "strict" and dx and dy:
                    if (x + dx, y) not in land or (x, y + dy) not in land:
                        continue
                labels[dest] = start
                stack.append(dest)
    return labels


def check(land):
    # Any strict diagonal can be replaced with two cardinal steps through a
    # clear side tile. This preserves connectivity, not shortest-path length.
    strict = components(land, "strict")
    require(strict == components(land, "cardinal"), "component partitions differ")
    return components(land, "loose"), strict


def roughness(land, trucks, oil, trees):
    require(len(trucks) == len(set(trucks)) == 4 and len(oil) == 32 and set(SITES) <= oil,
            "unexpected Roughness fixture")
    # An illustrative route through three tree tiles, not an engine demolition test.
    gap = {(85, 48), (82, 46), (84, 41)}
    require(gap <= trees & land, "tree positions changed")
    print("Roughness probes (control, left, centre, right) and reachable oil count")
    print("Strict and cardinal fills must agree on every component.")
    for desc, blocked, missing in (("terrain", set(), SITES[:2]),
                                   ("trees blocked", trees, SITES),
                                   ("gap cleared", trees - gap, SITES[:2])):
        loose, strict = check(land - blocked)
        for start in sorted(trucks):
            results = []
            for name, labels, excluded in (("loose", loose, ()), ("strict", strict, missing)):
                reached = {p for p in oil if labels[p] == labels[start]}
                probes = tuple(labels[p] == labels[start] for p in PROBES)
                expected = (True,) + tuple(p not in excluded for p in SITES)
                require(probes == expected and oil - reached == set(excluded),
                        f"{desc}, {start}, {name}: unexpected probes or oil sites")
                flags = "".join("Y" if flag else "N" for flag in probes)
                results.append(f"{name} {flags} {len(reached)}")
            print(f"{desc:14} {start!s:9}", *results, sep="    ")


def survey(maps):
    tested = changed = pairs = lost = 0
    for folder in sorted(maps.iterdir()):
        if not folder.is_dir():
            continue
        if (folder / "game.js").exists():
            print("Skipped scripted map", folder.name)
            continue
        land, trucks, oil, _ = load(folder)
        loose, strict = check(land)
        tested += 1
        changed += loose != strict
        pairs += len(trucks) * len(oil)
        diff = [(a, b) for a in trucks for b in oil
                if loose[a] == loose[b] and strict[a] != strict[b]]
        if diff:
            print(folder.name, len(diff), "truck/oil pairs changed", sorted({b for a, b in diff}))
        lost += len(diff)
    print(f"{tested} static maps. Cardinal and strict agree on every land component.")
    print(f"Loose land components differ on {changed} maps. "
          f"Loose alone connects {lost}/{pairs} truck/oil pairs.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkout", type=Path)
    parser.add_argument("--all", action="store_true", help="also survey static skirmish maps")
    args = parser.parse_args()
    base = args.checkout / "data/mp/multiplay/maps"
    roughness(*load(base / "2c-Roughness"))
    if args.all:
        survey(base)
