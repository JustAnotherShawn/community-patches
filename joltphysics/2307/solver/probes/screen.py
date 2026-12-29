"""Replay each binary on matching inputs, then compare cases by their identities."""
from pathlib import Path
import csv,sys,os,subprocess as sp,concurrent.futures as cf
from diff import load
dest=Path(sys.argv[1]);dest.mkdir(exist_ok=False)
bins=[Path(n).resolve() for n in sys.argv[2:]]
assert len(bins)>=2 and len({b.name for b in bins})==len(bins)
from cases import rows
def get(job):
 n,seed,opts,b=job
 p=dest/f'{b.name}-{n}-{seed}.log'
 with p.open('x') as f:sp.run([b,'240',str(seed)],stdout=f,env=dict(PATH=os.environ['PATH'],SHOW='5000',**{k:str(v)for k,v in opts.items()}),check=True)
 return load(p)
w=csv.writer(sys.stdout,delimiter='\t',lineterminator='\n')
w.writerow('name seed build judged base_flags flags cleared new new_stops new_sharp max_new_peak_mm'.split())
with cf.ThreadPoolExecutor(4) as pool:
 for n,seed,opts in rows:
  data=list(pool.map(get,[(n,seed,opts,b) for b in bins]))
  a,total=data[0]
  for exe,(b,t) in zip(bins[1:],data[1:]):
   assert t==total
   new=b.keys()-a.keys()
   w.writerow([n,seed,exe.name,total,len(a),len(b),len(a.keys()-b.keys()),len(new),sum('did not arrive' in b[i] for i in new),sum('cr 0 ' in b[i] for i in new),max([float(b[i].split('peak ')[1].split()[0]) for i in new] or [0])]);sys.stdout.flush()
   with (dest/'new.txt').open('a') as f:
    for key in sorted(new):print(n,seed,exe.name,*key,b[key],file=f)
