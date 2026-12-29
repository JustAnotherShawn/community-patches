"""Compare six probes against trusted local Apple Silicon Jolt Release builds."""
import argparse
import json
from pathlib import Path
import shlex
import subprocess
from tempfile import TemporaryDirectory

sources = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("destination", type=Path)
parser.add_argument("builds", nargs="+", type=Path)
parser.add_argument("--control", action="store_true", help="record expected failures on unpatched builds")
args = parser.parse_args()
out = args.destination.resolve()
out.mkdir(parents=True, exist_ok=False)
failures = []
for build in args.builds:
    build = build.resolve()
    folder = out / build.name
    folder.mkdir()
    commands = json.loads((build / "compile_commands.json").read_text())
    entry = next(row for row in commands if row["file"].endswith("/CollideShapeTests.cpp"))
    command = shlex.split(entry["command"])
    flags = command[:command.index("-Winvalid-pch" if "-Winvalid-pch" in command else "-o")]
    with TemporaryDirectory(dir=folder) as temp:
        for name in ("repro", "rim_axes", "tangent", "rim", "holdout", "grid"):
            exe = Path(temp) / name
            subprocess.run([*flags, sources / (name + ".cpp"), build / "libJolt.a",
                            "-framework", "CoreFoundation", "-o", exe], check=True, cwd=build)
            proc = subprocess.run([exe], capture_output=True, text=True, timeout=180, cwd=temp)
            if proc.returncode not in (0, 1) or not proc.stdout:
                raise RuntimeError(f"{name} failed to run ({proc.returncode}): {proc.stderr}")
            (folder / (name + ".txt")).write_text(proc.stdout)
            if proc.returncode:
                failures.append((build.name, name))
            print(build.name, name, "exit", proc.returncode, flush=True)
if failures and not args.control:
    raise SystemExit(f"Focused checks failed: {failures}")
