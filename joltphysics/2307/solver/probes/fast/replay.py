"""Verify the tight LinearCast comparison on two trusted macOS CMake Release builds."""
import csv, io, json, math, os, shlex, statistics, subprocess as sp, sys
from pathlib import Path
src = Path(__file__).resolve().parent
out = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=False)
env = {k:v for k,v in os.environ.items() if k not in 'NO_CACHE NO_REDUCE FREE SLOP SPEC CCD CASTP TRACE MM'.split()}

def compile_probe(build,name,label):
    rec = next(r for r in json.loads((build/'compile_commands.json').read_text()) if r['file'].endswith('/CollideShapeTests.cpp'))
    cmd = shlex.split(rec['command'])
    flags = cmd[:cmd.index('-o' if '-Winvalid-pch' not in cmd else '-Winvalid-pch')]
    exe = out/(label+'-'+name)
    sp.run([*flags,src/(name+'.cpp'),build/'libJolt.a','-framework','CoreFoundation','-o',exe],check=True)
    return exe

def read(s):
    rows = list(csv.DictReader(io.StringIO(s),delimiter='\t'))
    if not rows or not all(math.isfinite(float(v)) for r in rows for v in r.values()):
        raise RuntimeError('Invalid probe data')
    return rows

def flag(r):
    if float(r['rise']) <= 0:
        return abs(float(r['vy']))>.0001 or abs(float(r['lost']))>.0001
    return float(r['vy'])<.0001

def counts(rows):
    return sum(flag(r) for r in rows)

rot=[]; phase=[]
for label,path in zip(('before','after'),sys.argv[2:4],strict=True):
    build=Path(path).resolve()
    exe=compile_probe(build,'rotations',label)
    raw=sp.check_output([exe],env=env,text=True)
    (out/(label+'-rotations.tsv')).write_text(raw)
    rot.append(read(raw))
    exe=compile_probe(build,'controlled',label)
    samples={}
    for free in (False,True):
        for mm in (5,0,1,-5,2.5,10):
            for n in (1,2):
                for use_ccd in (True,False):
                    e=env|{'MM':str(mm)}
                    if free: e['FREE']='1'
                    if use_ccd: e.update(CCD='.1', CASTP='.0001')
                    key=('free' if free else 'locked', str(float(mm)), 'cc' if use_ccd else 'default',n)
                    text=sp.check_output([exe,str(n)],env=e,text=True)
                    samples[key]=read(text)
                    (out/(label+'-'+'-'.join(map(str,key))+'.tsv')).write_text(text)
                    if len(samples[key])!=64: raise RuntimeError('Missing phase')
    phase.append(samples)
a,b=rot
def key(r):
    return tuple(r[k] for k in ('rise','speed','yaw','tilt','axis','free'))
if len(a)!=17280 or list(map(key,a))!=list(map(key,b)): raise RuntimeError('Mismatched rotation data')
with (out/'rotations.tsv').open('w') as f:
    print('mm\tcount\twrong_before\twrong_after\tchanged\tmax_after_vy_abs\tmax_after_lost_abs',file=f)
    for h in sorted(set(float(r['rise']) for r in a)):
        rows=[(u,v) for u,v in zip(a,b) if float(u['rise'])==h]
        print(1000*h,len(rows),sum(flag(u) for u,v in rows),sum(flag(v) for u,v in rows),sum(u!=v for u,v in rows),max(abs(float(v['vy'])) for u,v in rows),max(abs(float(v['lost'])) for u,v in rows),sep='\t',file=f)
with (out/'pairs.tsv').open('w') as f:
    print('motion\tmm\tmode\tsteps\tcount\tchanged\tlift_before\tlift_after\tmax_final_support_err_mm',file=f)
    for k in sorted(phase[0]):
        u,v=phase[0][k],phase[1][k]
        print(*k,len(u),sum(a!=b for a,b in zip(u,v)),sum(float(r['peak_mm'])>.1 for r in u),sum(float(r['peak_mm'])>.1 for r in v),max(abs(float(r['end_low'])-float(k[1])) for r in v),sep='\t',file=f)
for name in ('rotations.tsv','pairs.tsv'):
    print(name, 'matches reference' if (out/name).read_bytes()==(src/'results'/name).read_bytes() else 'DIFFERS - inspect outputs')
