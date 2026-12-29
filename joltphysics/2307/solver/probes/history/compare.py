"""Run ten fixed fixtures in a temporary copy and use an existing trusted CMake/Ninja unit build."""
from pathlib import Path
import json,shlex,subprocess as sp,sys,tempfile
b=Path(sys.argv[1]).resolve()
here=Path(__file__).resolve().parent
r=next(a for a in json.loads((b/'compile_commands.json').read_text()) if a['file'].endswith('UnitTests/Physics/PhysicsTests.cpp'))
src=Path(r['file'])
s=src.read_text()
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    at=s.index('\tTEST_CASE("TestPhysicsTestContext")')
    test=d/'PhysicsTests.cpp'
    test.write_text('#include <Jolt/Jolt.h>\n#include <Jolt/Physics/Collision/Shape/CylinderShape.h>\n'+s[:at]+(here/'fixtures.inc').read_text()+s[at:])
    cmd=shlex.split(r['command'])
    old=cmd[cmd.index('-o')+1]
    obj=d/'climb.o'
    cmd[cmd.index('-o')+1]=str(obj)
    cmd[cmd.index('-c')+1]=str(test)
    sp.run(cmd,check=True,cwd=b)
    link=sp.check_output(['ninja','-t','commands','UnitTests'],text=True,cwd=b).splitlines()[-1]
    args=shlex.split(link.split('&&')[1])
    args[args.index(old)]=str(obj)
    if len(sys.argv)>2:args[args.index('libJolt.a')]=str(Path(sys.argv[2]).resolve())
    exe=d/'test'
    args[args.index('-o')+1]=str(exe)
    sp.run(args,check=True,cwd=b)
    for name in __import__('re').findall(r'TEST_CASE\("(Replay\w+)"', (here/'fixtures.inc').read_text()):
        p=sp.run([exe,'--no-colors','--test-case='+name],cwd=d,text=True,capture_output=True)
        assert p.returncode in (0,1) and 'test cases: 1 |' in ' '.join(p.stdout.split()) and ('SUCCESS!' in p.stdout or 'FAILURE!' in p.stdout),p
        print(name,'PASS' if p.returncode==0 else 'FAIL',flush=True)
        print(p.stdout.replace(str(d)+'/','').replace(str(src.parents[2])+'/',''))
