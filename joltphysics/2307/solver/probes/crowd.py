"""Run the stress scenarios from compiled local probes, keeping one row per seed and mode."""
import sys, os, re, subprocess, csv, statistics
from pathlib import Path
out=Path(sys.argv[1])
out.mkdir(parents=True,exist_ok=True)
names=['grid40','grid52','reverse','riders','slow','fast','friction','wide','plate','free','locked','holdout','holdout-lock','order','grip']
variables='MODE DELTA TILE GRID NB SIZE PLATE MAXC LEVELS STEPS DROP OFFSET RIDE DRIFT REVERSE MU LOCK'.split()
env={k:v for k,v in os.environ.items() if k not in variables}
jobs=[]
for label,bits,n in [
 ('grid40',dict(GRID=40),20),('grid52',{},20),('reverse',dict(REVERSE=1),10),
 ('riders',dict(RIDE=3),10),('slow',dict(DRIFT=.08,MU=0,STEPS=16),10),
 ('fast',dict(DRIFT=3,MU=0,STEPS=16),10),('friction',dict(DRIFT=3,MU=.4,STEPS=16),10),
 ('wide',dict(DELTA=2),5),('plate',dict(PLATE=1,GRID=64,TILE=.125),5)]:
    for seed in range(1,n+1):jobs.append((label,seed,dict(MAXC=700,GRID=52,DELTA=1)|bits))
for label,bits,start,n in [('free',{},1,40),('locked',dict(LOCK=1),1,40),('holdout',{},101,60),('holdout-lock',dict(LOCK=1),101,60),('order',dict(REVERSE=1),101,30),('grip',dict(MU=.1),101,30)]:
    for seed in range(start,start+n):jobs.append((label,seed,dict(MODE='slide',DELTA=1)|bits))
def parse(s,pattern):
    r=re.search(pattern,s)
    return r[1] if r else ''
def report(rows):
    for label in names:
        cases=[row for row in rows if row[0]==label]
        hops=[float(row[7]) for row in cases if row[7]]
        score=([round(statistics.median(hops),4),max(hops),sum(h>5 for h in hops),sum(h>20 for h in hops)] if hops else [max(int(row[2]) for row in cases),min(float(row[5]) for row in cases),max(float(row[6]) for row in cases),'-'])
        print(label,len(cases),sum(int(row[3]) for row in cases),*score,sep='\t')
for folder in sys.argv[2:]:
    build=Path(folder).resolve()
    print(build.name,flush=True)
    rows=[]
    with (out/(build.name+'-grid.tsv')).open('x') as dest:
        w=csv.writer(dest,delimiter='\t',lineterminator='\n')
        w.writerow('case seed last_callbacks failed_ticks error_bits min_end_mm max_end_mm peak_hop_mm deepest_mm speed_loss_m_s jitter_m_s tilt_rad points_last'.split())
        for label,seed,bits in jobs:
            text=subprocess.check_output([build/'crowd',str(seed)],text=True,env=env|{k:str(v) for k,v in bits.items()})
            row=[label,seed]+[parse(text,pattern) for pattern in [r'manifolds per step (\d+)',r'update errors (\d+)',r'error bits (\d+)',r'clearance ([-.0-9]+)',r' to ([-.0-9]+) mm',r'hop ([-.0-9]+)',r'deepest (?:ever )?([-.0-9]+)',r'speed lost ([-.0-9]+)',r'jitter ([-.0-9]+)',r'tilt ([-.0-9]+)',r'contact points (\d+)']]
            assert row[3] and row[4] and row[8] and (row[7] or row[6])
            rows.append(row); w.writerow(row)
    report(rows)
