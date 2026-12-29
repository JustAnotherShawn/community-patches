"""Print dispatch measurements from each trusted Apple Silicon CMake Release build."""
import csv
import json
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

if len(sys.argv) < 2:
    raise SystemExit("Usage: python3 probe.py BUILD_DIR [BUILD_DIR ...]")
labels = (
    "box_t box_dot box_both_t box_both_dot sphere_t sphere_dot sphere_both_t sphere_both_dot "
    "closest_feature plane_gap_m q2_minus_r2_m2 box_first_depth_m capsule_first_depth_m"
).split()
writer = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
writer.writerow(["build", *labels])
source = Path(__file__).resolve().with_name("probe.cpp")
for path in sys.argv[1:]:
    build = Path(path).resolve()
    db = json.loads((build / "compile_commands.json").read_text())
    record = next(r for r in db if r["file"].endswith("/CollideShapeTests.cpp"))
    command = shlex.split(record["command"])
    flags = command[:command.index("-Winvalid-pch" if "-Winvalid-pch" in command else "-o")]
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "probe"
        subprocess.run([*flags, source, build / "libJolt.a", "-framework", "CoreFoundation", "-o", exe],
                       cwd=build, check=True)
        row = subprocess.check_output([exe], cwd=tmp, text=True, timeout=60).strip().split("\t")
    if len(row) != len(labels):
        raise ValueError("Incomplete probe output from " + build.name)
    writer.writerow([build.name, *row])
