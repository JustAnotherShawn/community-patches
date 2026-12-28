"""Run from a fresh scratch directory containing the fully patched upstream checkout."""
from collections import Counter
from pathlib import Path
import os, subprocess, shutil, sys

def check(path):
    equal=(path/'equal-tail.log').read_text().splitlines()
    assert len(equal)==65 and equal[-1]=='total=64 failed=0'
    assert all(s.startswith('OK ') for s in equal[:-1])
    seen={}
    for line in (path/'raw.log').read_text().splitlines():
        thread,i,classification=line.split(' ',2)
        assert (thread,i) not in seen
        seen[thread,i]=classification
    report=Counter(seen.values())
    print('Mixed representations 64/64')
    for key,value in sorted(report.items()):
        print(value,key)
    assert len(seen)==9000
    assert report==Counter({
        'right':4957, 'right (reversed, refused)':3162,
        'offset larger than the key type decimal':776,
        'other error, reversed decimal: type_coercion caused by Arrow error':54,
        'REFUSED VALID decimal: type_coercion caused by Arrow error':51,
    })

def build_and_run(scratch):
    here=Path(__file__).resolve().parent
    scratch=scratch.resolve()
    work=scratch/'mixed-runner'
    out=scratch/'mixed-logs'
    out.mkdir()
    shutil.copytree(here.parent/'runner',work)
    (work/'tests').mkdir(exist_ok=True)
    shutil.copyfile(here/'equal-tail.rs',work/'src/bin/equal_tail.rs')
    shutil.copyfile(here/'mixed_pairs.rs',work/'tests/mixed_pairs.rs')
    env=dict(os.environ,CARGO_NET_OFFLINE='true')
    for key in ['ONLY','FOCUS','DURATIONS','LOG']:
        env.pop(key,None)
    args=['--locked','--offline','--target-dir',str(scratch/'target')]
    def invoke(file,command):
        with (out/file).open('x') as log:
            subprocess.run(command,cwd=work,env=env,check=True,stdout=log)
    invoke('equal-tail.log',['cargo','run',*args,'--bin','equal_tail'])
    env.update(KIND='0',PAIRS='1',FLOATS='1',THREADS='2',N='9000',SEED='28123519',LOG=str(out/'raw.log'))
    invoke('mixed_pairs.log',['cargo','test',*args,'--test','mixed_pairs','--','--nocapture'])
    check(out)

if __name__=='__main__':
    if sys.argv[1]=='--logs':
        check(Path(sys.argv[2]))
    else:
        build_and_run(Path(sys.argv[1]))
