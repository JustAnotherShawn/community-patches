"""Compile local probes from trusted Jolt Ninja Release builds on Apple Silicon."""
from pathlib import Path
import os,json,shlex,subprocess as sp,sys
here=Path(__file__).resolve().parent
out=Path(sys.argv[1]).resolve()
out.mkdir(parents=True,exist_ok=True)
for folder in sys.argv[2:]:
    build=Path(folder).resolve()
    record=next(r for r in json.loads((build/'compile_commands.json').read_text()) if r['file'].endswith('/CollideShapeTests.cpp'))
    flags=shlex.split(record['command'])
    flags=flags[:flags.index('-o' if '-Winvalid-pch' not in flags else '-Winvalid-pch')]
    dest=out/build.name
    dest.mkdir(exist_ok=True)
    for f in sorted(here.glob('*.cpp')):
        if os.environ.get('PROBE') and f.stem != os.environ['PROBE']: continue
        sp.run([*flags,f,build/'libJolt.a','-framework','CoreFoundation','-o',dest/f.stem],cwd=build,check=True)
        print(build.name,f.stem,flush=True)
