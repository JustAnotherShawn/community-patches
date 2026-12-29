"""Compile a test with the flags of trusted local Apple Silicon Release builds."""
import json,os,sys,subprocess as sp,shlex
from pathlib import Path
out=Path(sys.argv[1]).resolve();out.mkdir(exist_ok=True,parents=True)
src=Path(sys.argv[2]).resolve()
for folder in sys.argv[3:]:
    b=Path(folder).resolve()
    cmd=shlex.split(next(a for a in json.loads((b/'compile_commands.json').read_text()) if a['file'].endswith('/CollideShapeTests.cpp'))['command'])
    flags=cmd[:cmd.index('-o' if '-Winvalid-pch' not in cmd else '-Winvalid-pch')]
    sp.run([*flags,src,b/'libJolt.a','-framework','CoreFoundation','-o',out/b.name],cwd=b,check=True)
