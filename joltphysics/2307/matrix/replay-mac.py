"""Replay the local matrix on a trusted CMake + Ninja build from build-mac.sh."""
import argparse
import json
import re
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('build', type=Path)
parser.add_argument('output', type=Path, help='new directory for replay output')
parser.add_argument('--bench', action='store_true', help='also run the timing probe once')
args = parser.parse_args()
build, out = args.build.resolve(), args.output.resolve()
src = Path(__file__).resolve().parent / 'checks'
if not __debug__:
    parser.error('Use normal Python with assertions enabled')
lib = build / 'libJolt.a'
commands = json.loads((build / 'compile_commands.json').read_text())
if not lib.exists() or out.exists():
    parser.error('Need a built Jolt static library and a fresh output directory')
out.mkdir(parents=True)
total = failures = 0


def compile_cpp(name, path, *extra):
    unit = '/GJKTests.cpp' if name == 'skinny' else '/CollideShapeTests.cpp'
    cmd = next(c for c in commands if c['file'].endswith(unit))
    flags = shlex.split(cmd['command'])
    stop = flags.index('-Winvalid-pch' if '-Winvalid-pch' in flags else '-o')
    exe = out / name
    subprocess.run([*flags[:stop], '-I' + str(src), *extra, src / path,
                    lib, '-framework', 'CoreFoundation', '-o', exe],
                   cwd=cmd['directory'], check=True)
    return exe


def run_table(command, filename):
    with filename.open('w') as f:
        proc = subprocess.run(list(map(str, command)), stdout=f, stderr=subprocess.PIPE,
                              text=True, check=True)
    return proc.stderr.strip()


def report(filename, expected, message=None):
    global total, failures
    with filename.open('rb') as f:
        n = sum(1 for _ in f) - 1
    assert n >= 0
    if message is not None:
        assert int(re.search(r'\bn=(\d+)', message)[1]) == expected, message
        filename.with_suffix('.summary').write_text(message + '\n')
        print(message)
    print(filename.relative_to(out), 'calls', expected, 'flagged', n, flush=True)
    total += expected
    failures += n


oracle = out / 'oracle_tests'
subprocess.run(['clang++', '-std=c++17', '-O2', '-ffp-contract=off',
                src / 'oracle_tests.cpp', '-o', oracle], check=True)
subprocess.run([oracle], check=True)
skinny = compile_cpp('skinny', 'skinny.cpp')
skin = subprocess.check_output([skinny], text=True)
(out / 'skinny.txt').write_text(skin)
print(skin.strip(), flush=True)
assert 'calls=9072 ' in skin
skin_ok = 'invalid=0 dist=0 axis=0 witness=0 tri_witness=0' in skin

probe = compile_cpp('probe', 'probe.cpp')
for mode, count in [(1, 29791), (2, 29791*20), (5, 29791*19), (4, 500000),
                    (7, 350000), (6, 500000), (3, 29791*76)]:
    f = out / f'core-{mode}.tsv'
    report(f, count * 2, run_table([probe, mode, count, 0, 1, 3, 2308, .01, 0], f))

envelope = compile_cpp('envelope', 'envelope.cpp')
for mode in (8, 9, 10, 11):
    for scale in (1, .125, 8):
        f = out / f'scaled-{mode}-{scale}.tsv'
        report(f, 200000, run_table([envelope, mode, 100000, 0, scale, 3, 784133, .01, 0], f))

mini = compile_cpp('mini', 'mini.cpp')
f = out / 'edge.tsv'
report(f, 917504, run_table([mini, 12, 917504, 0, 1, 2, 2308, .01, 0], f))
for exe, mode, idx in [(mini, 12, 802851), (probe, 3, 508858)]:
    run_table([exe, mode, 1, idx, 1, 3, 2308, .01, 1], out / f'case-{idx}.tsv')
cy = compile_cpp('cylinder', 'cylinder.cpp')
for scale in (1, .125, 8):
    f = out / f'cylinder-{scale}.tsv'
    report(f, 80000, run_table([cy, scale], f))

for folder, count in [('parallel', 30000), ('held', 60000), ('blind', 72000), ('transforms', 144000)]:
    is_parallel = folder in ('parallel', 'held')
    group = 'parallel' if is_parallel else folder
    exe = compile_cpp(folder + '-check', group + ('/parallel.cpp' if is_parallel else '/check.cpp'),
                      *(['-DHOLDOUT'] if folder == 'held' else []))
    target = out / group / 'run'
    if folder == 'held':
        target /= 'held'
    target.mkdir(parents=True)
    f = target / ('cases.tsv' if is_parallel else 'results.tsv')
    run_table([exe], f)
    with f.open('rb') as stream:
        assert sum(1 for _ in stream) == count + 1
    script = src / group / ('summary.py' if is_parallel else 'compare.py')
    local = out / group / script.name
    shutil.copyfile(script, local)
    cmd = [sys.executable, '-B', local, 'run']
    if folder == 'held':
        cmd.append('--held')
    subprocess.run(cmd, check=True)
    report(target / 'flags.tsv', count)

assert total == 13475016
print('Matrix calls', total, 'flags', failures, 'thin-triangle control clean', skin_ok, flush=True)
if args.bench:
    bench = compile_cpp('bench', 'bench.cpp')
    run_table([bench], out / 'timings.txt')
sys.exit(0 if failures == 0 and skin_ok else 1)
