"""Run pinned and additional seed blocks. Compare identities, not just totals."""
import subprocess as sp, sys, concurrent.futures as cf, os, csv
from pathlib import Path
p=Path(__file__).resolve().parents[1]/'probes'
sys.path.insert(0,str(p))
from cases import rows
from diff import load
assert __debug__
offset=int(sys.argv[1])
builds=sys.argv[2:]
root=Path('raw')/str(offset)
root.mkdir(parents=True,exist_ok=True)
def run(job):
    name,seed,options,b=job
    exe=Path('bin/stairs')/b
    seed+=offset
    f=root/f'{b}-{name}-{seed}.log'
    if not f.exists():
        with f.with_suffix('.tmp').open('w') as s:
            sp.run([exe,'240',str(seed)],stdout=s,env={'PATH':os.environ['PATH'],'SHOW':'5000'}|{k:str(v) for k,v in options.items()},check=True)
        f.with_suffix('.tmp').replace(f)
    data,n=load(f)
    assert n==2352
    return [b,name,seed,n,len(data),sum('did not arrive' in l for l in data.values()),sum(float(l.split('peak ')[1].split()[0])>20 for l in data.values())]
with cf.ThreadPoolExecutor(int(os.getenv('JOBS',3))) as pool:
    for b in builds:
        with (root/(b+'.tsv')).open('w') as f:
            w=csv.writer(f,delimiter='\t',lineterminator='\n')
            w.writerow('build test seed judged flags timeouts over20mm'.split())
            for r in pool.map(run,[(n,s,o,b) for n,s,o in rows]):
                w.writerow(r); f.flush()
                print(*r,flush=True)
if len(builds)>1:
    with open(f'results/screen-{offset}.tsv','w') as f:
        sp.run([sys.executable,'-B',p/'compare.py',f'results/new-{offset}.tsv',*[x for b in builds for x in (root,b)]],check=True,stdout=f)
