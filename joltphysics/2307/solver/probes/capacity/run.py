"""Run against trusted CMake/Ninja Jolt builds. Use a fresh output directory."""
import json, shlex, subprocess as sp, sys
from pathlib import Path

here = Path(__file__).resolve().parent
build, output = (Path(s).resolve() for s in sys.argv[1:3])
lib = Path(sys.argv[3]).resolve() if len(sys.argv) > 3 else build / "libJolt.a"
output.mkdir(parents=True, exist_ok=False)
db = json.loads((build / "compile_commands.json").read_text())
record = next(r for r in db if r["file"].endswith("/CollideShapeTests.cpp"))
flags = shlex.split(record["command"])
flags = flags[:flags.index("-o" if "-Winvalid-pch" not in flags else "-Winvalid-pch")]
print("probe budget scenes update_errors misses worst_error worst_velocity")
for name in ["axisgrid", "many", "cold", "restitution"]:
    src = here / (name + ".cpp")
    exe = output / name
    sp.run([*flags, src, lib, "-framework", "CoreFoundation", "-o", exe], cwd=build, check=True)
    result = sp.check_output([exe], text=True)
    (output / (name + ".txt")).write_text(result)
    rows = [[float(v) for v in line.split()] for line in result.splitlines()[1:]]
    assert len(rows) == dict(axisgrid=1920, many=3840, cold=3840, restitution=864)[name]
    for budget in sorted({int(r[4]) for r in rows}):
        g = [r for r in rows if r[4] == budget]
        print(name, budget, len(g), sum(bool(r[9]) for r in g), sum(r[-2] > 0.1 for r in g),
              max(r[-2] for r in g), max(r[-1] for r in g), flush=True)
