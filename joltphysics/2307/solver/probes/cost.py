"""Round-robin resting probe. Time excludes the first 120 of 240 updates per invocation."""
import os,sys,statistics,subprocess as sp,re,csv
from pathlib import Path
bins=[Path(x).resolve() for x in sys.argv[1:]]
assert bins and len(set(x.name for x in bins))==len(bins)
env={k:v for k,v in os.environ.items() if k not in 'MODE DELTA TILE GRID NB SIZE PLATE MAXC LEVELS STEPS DROP OFFSET RIDE DRIFT REVERSE MU LOCK WHO TRACE CACHE REDUCE'.split()}
w=csv.writer(sys.stdout,delimiter='\t',lineterminator='\n')
w.writerow(['build','span_mm','runs','median_us','min_us','max_us','samples_us'])
for d in (1,19):
    results={b:[] for b in bins}
    for n in range(8):
        for b in bins[n%len(bins):]+bins[:n%len(bins)]:
            s=sp.check_output([b/'cobbles','1'],env=env|dict(GRID='40',DELTA=str(d),MAXC='8192',CACHE='1'),text=True)
            assert 'update errors 0,' in s
            if n:results[b].append(float(re.search(r'([0-9.]+) us per step',s)[1]))
    for b,v in results.items():
        w.writerow([b.name,d,len(v),statistics.median(v),min(v),max(v),','.join(map(str,v))])
