"""Build the three CPU variants in a temporary checkout. Requires Python 3.9+."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import statistics
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
from instrument import instrument

HERE = Path(__file__).resolve().parent
BASE = "7b923e60af99239b876f33c192b736623ab573cf"
PATCH_SHA = "28a9bd1d1175dbd0125f2d1b500ee9905714f5375b5819a6bb93ad60acb012e3"
STAGES = ("stock", "submitted", "corrected")
TARGETS = ("check", "count-equal", "nonuniform")


def run(*cmd, cwd, **kwargs):
    return subprocess.run(list(map(str, cmd)), cwd=cwd, check=True, **kwargs)


def unpack(raw, variant):
    runs = []
    for line in raw.splitlines():
        tag, *v = line.split()
        if tag == "run":
            threads, depth, trial = map(int, v[:3])
            case = dict(variant=variant, threads=threads, depth=depth, trial=trial,
                        value=float(v[3]), lanes=[])
            runs.append(case)
        elif tag == "lane":
            lane = dict(zip(("first", "limit", "scratch", "arrive", "release", "end"), map(int, v[:6])))
            lane.update(sent=float(v[6]), retained=float(v[7]), spans=[])
            case["lanes"].append(lane)
        elif tag == "span":
            lane["spans"].append(list(map(int, v)))
        else:
            raise ValueError("Unexpected trace record")
    chosen = []
    for entry in runs:
        assert len(entry["lanes"]) == entry["threads"]
        for worker in entry["lanes"]:
            assert len(worker["spans"]) == (16 if entry["depth"] else 1)
            assert 0 <= worker["arrive"] <= worker["release"] <= worker["end"]
        entry["duration"] = max(w["end"] for w in entry["lanes"])
        if not entry["depth"]:
            chosen.append(entry)
    for t in (4, 8):
        for d in (512, 4096, 8192):
            group = [r for r in runs if r["threads"] == t and r["depth"] == d]
            assert len(group) == 9
            mid = statistics.median(r["duration"] for r in group)
            chosen.append(next(r for r in group if r["duration"] == mid))
    return chosen


def build(src, out, patch, mode):
    build_dir = src / "build"
    cpu = src / "ggml/src/ggml-cpu"
    ops = cpu / "ops.cpp"
    names = ("trace",) if mode == "trace" else TARGETS
    for name in names:
        shutil.copyfile((HERE if name == "trace" else HERE.parent) / (name+".cpp"), src / (name+".cpp"))
    if mode == "trace":
        for dest in (cpu, src):
            shutil.copyfile(HERE / "events.hpp", dest / "events.hpp")
    with (src / "CMakeLists.txt").open("a") as f:
        for name in names:
            f.write(f"\nadd_executable(lab-{name} {name}.cpp)\n"
                    f"target_compile_features(lab-{name} PRIVATE cxx_std_17)\n"
                    f"target_link_libraries(lab-{name} PRIVATE ggml ggml-cpu ggml-base)\n"
                    f'set_target_properties(lab-{name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "$<1:${{CMAKE_BINARY_DIR}}/lab>")\n')
    run("cmake", "-S", ".", "-B", build_dir, "-DCMAKE_BUILD_TYPE=Release",
        "-DBUILD_SHARED_LIBS=OFF", "-DGGML_NATIVE=ON", "-DGGML_METAL=OFF",
        "-DGGML_ACCELERATE=OFF", "-DGGML_BLAS=OFF", "-DGGML_OPENMP=OFF",
        "-DLLAMA_BUILD_SERVER=OFF", "-DLLAMA_BUILD_TESTS=OFF", "-DLLAMA_BUILD_EXAMPLES=OFF",
        "-DLLAMA_OPENSSL=OFF", "-DGGML_CCACHE=OFF", cwd=src)
    records = []
    for variant, change in zip(STAGES, (None, patch, HERE.parent/"fix-loss-layout.patch")):
        if change:
            run("git", "apply", "--check", change, cwd=src)
            run("git", "apply", change, cwd=src)
        clean = ops.read_bytes()
        if mode == "trace":
            ops.write_text(instrument(ops.read_text(encoding="utf-8")), encoding="utf-8")
        run("cmake", "--build", build_dir, "--config", "Release", "--parallel", "4",
            "--target", *("lab-"+name for name in names), cwd=src)
        for name in names:
            exe = build_dir/"lab"/("lab-"+name+(".exe" if sys.platform == "win32" else ""))
            if name == "trace":
                raw = run(exe, cwd=src, text=True, stdout=subprocess.PIPE).stdout
                records.extend(unpack(raw, variant))
            elif name == "check":
                with (out / (variant+".txt")).open("w") as log:
                    for trial in range(20):
                        p = subprocess.run([str(exe)], text=True, stdout=subprocess.PIPE, cwd=src)
                        if p.returncode not in (0, 1) or p.stdout.count("threads=") != 3:
                            raise RuntimeError("Incomplete loss check")
                        print(f"trial={trial+1}", p.stdout, sep="\n", end="", file=log)
                        if p.returncode == 1 and variant != "submitted":
                            raise RuntimeError("Unexpected loss mismatch in "+variant)
            elif name == "count-equal" or variant != "submitted":
                with (out / (variant+"-"+name+".txt")).open("w") as log:
                    run(exe, cwd=src, stdout=log)
        if mode == "trace":
            ops.write_bytes(clean)
    if mode == "trace":
        path = out / "workers.json"
        path.write_text(json.dumps(dict(base=BASE, runs=records), allow_nan=False, separators=(",", ":")))
        print("Saved", path)
    else:
        import re
        for tag in STAGES:
            raw = (out/(tag+".txt")).read_text()
            for threads in (1, 4, 8):
                errors = re.findall(rf"^threads={threads} failures=(\d+)/32", raw, re.M)
                if len(errors) != 20:
                    raise RuntimeError("Incomplete batch")
                print(tag, threads, "threads", sum(map(int, errors)), "failures out of 640")
        same = (out/"stock-nonuniform.txt").read_bytes() == (out/"corrected-nonuniform.txt").read_bytes()
        print("Matching nonuniform reports", same)
        if not same:
            raise RuntimeError("Review the nonuniform results")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=["trace", "verify"])
    parser.add_argument("attachment", type=Path, help="Original false-sharing-fixes.patch")
    parser.add_argument("out", type=Path, help="A new output directory")
    parser.add_argument("--source", help="Optional local llama.cpp Git repository containing b13368")
    args = parser.parse_args()
    patch = args.attachment.resolve()
    if hashlib.sha256(patch.read_bytes()).hexdigest() != PATCH_SHA:
        parser.error("Attachment differs from the tested revision")
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    with tempfile.TemporaryDirectory(prefix="workers-") as temp:
        src = Path(temp)
        run("git", "init", "-q", cwd=src)
        source = Path(args.source).resolve() if args.source else "https://github.com/ggml-org/llama.cpp.git"
        run("git", "fetch", "--depth=1", source, BASE, cwd=src)
        run("git", "-c", "core.autocrlf=false", "checkout", "--detach", BASE, cwd=src)
        build(src, out, patch, args.mode)


if __name__ == "__main__":
    main()
