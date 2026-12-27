"""Check actual Warzone 2100 continent fills against a static terrain oracle.

Run: python3 check_cpp.py /path/to/warzone2100 [--patches ../changes]
Uses a 4.7.0 checkout, Git, a C++17 compiler and the adjacent terrain.py.
Only the offset table and fill functions come from src/map.cpp. The adapter
models land, water and cliffs with full scroll bounds and no dynamic blockers.
This tests component labels, not movement, route endpoints or path cost.
"""

import argparse
from array import array
from collections import Counter
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from terrain import components, load, require

ADAPTER = r"""
#include <cassert>
#include <cstdint>
#include <iostream>
#include <vector>
#define debug(...) ((void)0)
struct Vector2i {
    int x, y;
    Vector2i(int a, int b): x(a), y(b) {}
    Vector2i operator+(Vector2i v) const { return {x + v.x, y + v.y}; }
};
struct MAPTILE { uint16_t limitedContinent = 42, hoverContinent = 42; int bits; };
std::vector<MAPTILE> tiles;
struct WorldMapState { int width, height; } state;
int &mapWidth = state.width, &mapHeight = state.height;
enum { WATER_BLOCKED = 1, LAND_BLOCKED = 2, FEATURE_BLOCKED = 4, AUX_MAP = 0,
       PROPULSION_TYPE_WHEELED = WATER_BLOCKED | FEATURE_BLOCKED,
       PROPULSION_TYPE_PROPELLOR = LAND_BLOCKED | FEATURE_BLOCKED,
       PROPULSION_TYPE_HOVER = FEATURE_BLOCKED };
MAPTILE *mapTile(int x, int y) {
    assert(0 <= x && x < mapWidth && 0 <= y && y < mapHeight);
    return &tiles[y * mapWidth + x];
}
MAPTILE *mapTile(Vector2i v) { return mapTile(v.x, v.y); }
MAPTILE *mapTile(WorldMapState&, int x, int y) { return mapTile(x, y); }
MAPTILE *mapTile(WorldMapState&, Vector2i v) { return mapTile(v); }
int blockTile(int x, int y, int) { return mapTile(x, y)->bits; }
int blockTile(WorldMapState&, int x, int y, int a) { return blockTile(x, y, a); }
bool fpathBlockingTile(int x, int y, int p) { return mapTile(x, y)->bits & p; }
bool fpathBlockingTileScrollIgnored(WorldMapState&, int x, int y, int p) {
    return fpathBlockingTile(x, y, p);
}
"""
DRIVER = r"""
int main() {
    std::cin >> mapWidth >> mapHeight;
    std::cin.get();
    tiles.resize(mapWidth * mapHeight);
    for (auto &tile : tiles) {
        int t = std::cin.get();
        assert(t >= 0);
        tile.bits = t == 7 ? WATER_BLOCKED : LAND_BLOCKED;
        if (t == 8) tile.bits |= FEATURE_BLOCKED;
    }
    mapFloodFillContinents(ARG);
    std::vector<uint16_t> out;
    for (auto t : tiles) out.push_back(t.limitedContinent);
    for (auto t : tiles) out.push_back(t.hoverContinent);
    std::cout.write(reinterpret_cast<const char*>(out.data()), out.size() * sizeof(uint16_t));
}
"""


def build(args, tmp, name, ref):
    original = subprocess.check_output(["git", "-C", args.checkout, "show", ref + ":src/map.cpp"])
    path = tmp / "src/map.cpp"
    path.write_bytes(original)
    patch = (args.patches / (name + ".patch")).read_bytes()
    subprocess.run(["git", "apply", "--include=src/map.cpp", "-"], input=patch, cwd=tmp,
                   env=dict(os.environ, GIT_CEILING_DIRECTORIES=str(tmp.parent)), check=True)
    stock = original.decode()
    patched = path.read_text()
    # Isolate the traversal change by keeping the stock seeding function.
    entry = "void mapFloodFillContinents("
    steps_only = patched[:patched.index(entry)] + stock[stock.index(entry):]
    for version, source in (("stock", stock), ("cardinal-only", steps_only), ("patched", patched)):
        start = source.index("#define NUM_DIR")
        code = source[start:source.index("void tileSetFire(", start)]
        driver = DRIVER.replace("ARG", "state" if name == "master" else "")
        exe = tmp / (name + "-" + version)
        subprocess.run([args.cxx, "-std=c++17", "-O2", "-x", "c++", "-", "-o", exe],
                       input=ADAPTER + code + driver, text=True, cwd=tmp, check=True)
        yield version, exe


def oracle(cells, labels, seeds):
    # Number components in row-major order from the first available seed.
    ids = {}
    for p in seeds:
        if p in labels:
            ids.setdefault(labels[p], len(ids) + 1)
    return array("H", (ids.get(labels.get(p), 0) for p in cells))


def check(folder, programs, totals):
    land, trucks, oil, _ = load(folder)
    data = (folder / "game.map").read_bytes()
    w, h = struct.unpack_from("<II", data, 8)
    table = (folder / "ttypes.ttp").read_bytes()[12:]
    types = struct.unpack(f"<{len(table)//2}H", table)
    raw = bytes(types[t & 511] for t, _ in struct.iter_unpack("<HB", data[16:16+3*w*h]))
    cells = [(x, y) for y in range(h) for x in range(w)]
    interior = [(x, y) for x, y in cells if 0 < x < w - 1 and 0 < y < h - 1]
    water = {(x, y) for x, y in interior if raw[y*w+x] == 7}
    hover = land | water
    old = [(x, y) for x, y in interior if x < w - 2 and y < h - 2]

    def partitions(mode):
        separated = components(land, mode)
        separated.update(components(water, mode))
        return separated, components(hover, mode)

    pairs = {}
    strict = partitions("strict")
    for version, seeds, (separated, combined) in (("stock", old, partitions("loose")),
                                                  ("cardinal-only", old, strict),
                                                  ("patched", interior, strict)):
        limited = oracle(cells, separated, seeds)
        amphibious = oracle(cells, combined, seeds)
        expected = (limited + amphibious).tobytes()
        for exe in programs[version]:
            result = subprocess.check_output([exe], input=f"{w} {h}\n".encode() + raw)
            require(result == expected, f"{folder.name}: {exe.name} mismatch")
        for kind, group, labels in (("land", land, limited), ("water", water, limited),
                                    ("hover", hover, amphibious)):
            zeros = sum(labels[y*w+x] == 0 for x, y in group)
            totals[version, kind] += zeros
            require(version != "patched" or not zeros, f"{folder.name}: unlabelled {kind} tile")
        ids = {(x, y): limited[y*w+x] for x, y in set(trucks) | oil}
        require(all(ids.values()), f"{folder.name}: unlabelled truck or oil")
        pairs[version] = {(t, o) for t in trucks for o in oil if ids[t] == ids[o]}
    require(pairs["patched"] <= pairs["stock"], f"{folder.name}: unexpected new connection")
    lost = pairs["stock"] - pairs["patched"]
    if lost:
        print(folder.name, len(lost), "pairs disconnected at", sorted({o for t, o in lost}))
    totals["pairs"] += len(trucks) * len(oil)
    totals["lost"] += len(lost)
    totals["tiles"] += w * h


def main(args):
    with tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parent) as scratch:
        tmp = Path(scratch)
        (tmp / "src").mkdir()
        programs = {"stock": [], "cardinal-only": [], "patched": []}
        for name, ref in (("release", args.release), ("master", args.master)):
            for version, exe in build(args, tmp, name, ref):
                programs[version].append(exe)
        totals = Counter()
        folders = sorted((args.checkout / "data/mp/multiplay/maps").glob("*/game.map"))
        require(len(folders) == 39, "expected 39 static 4.7.0 maps (scripts excluded)")
        for path in folders:
            check(path.parent, programs, totals)
        print(f"All 6 fills match the oracle on {len(folders)} maps, {totals['tiles']} tiles.")
        for version in programs:
            print(version, "zero IDs (land, water, hover):",
                  *(totals[version, k] for k in ("land", "water", "hover")))
        print(f"Changed {totals['lost']}/{totals['pairs']} truck/oil pairs.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkout", type=Path)
    parser.add_argument("--patches", type=Path, default=Path(__file__).resolve().parents[1] / "changes")
    parser.add_argument("--release", default="7d3d8e51a61ceee89e6bf672a41337e1a9cd7392")
    parser.add_argument("--master", default="39fd717a8e1f26f63d5e31e7c1f5e57a1db6e4e1")
    parser.add_argument("--cxx", default="c++")
    main(parser.parse_args())
