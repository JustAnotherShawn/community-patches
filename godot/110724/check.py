"""Validate the captured measurements offline. Run without -O."""
from pathlib import Path
import json, csv, statistics
if not __debug__: raise RuntimeError("Run without -O")
base=Path(__file__).resolve().parent/'results'
def rows(file):
    with (base/file).open() as f:return list(csv.DictReader(f))
data=rows('timings.csv')
for w,b,n,step in [(1,1,17,121),(2,1,20,103),(2,64,20,103),(4,1,24,86)]:
    assert step==2048//n+1
    for lab in ('stock','patched'):
        trace=json.loads((base/f'{lab}-w{w}-b{b}.json').read_text())
        for i,phase,c,r,live,done,old,calls,compressed,name in trace:
            slots=''.join(k*size for k,size in compressed)
            assert len(slots)==2048 and c-r==live==2048-slots.count('.')
            assert done==slots.count('o')+slots.count('d') and old==slots.count('o')
            if i<step and phase=='after':
                assert calls==0 and c==i*n and done==live==(c if lab=='stock' else 0)
            if lab=='patched' and i<=160 and phase=='after': assert live==0
        full=[v for v in trace if v[1]=='full']
        if lab=='stock': assert len(full)==1 and full[0][:8]==[step,'full',2048,0,2048,2040,2040,0]
        else: assert not full
        runs=[r for r in data if r['build']==lab and r['mode']=='fixed' and int(r['workers'])==int(r['occupied'])==w and int(r['bodies'])==b]
        assert len(runs)==(8 if (w,b)==(2,1) else 4)
        assert all(int(r['warn'])==(lab=='stock') for r in runs)
        if lab=='stock':assert all(int(r['worst_tick'])==step for r in runs)
        print(lab,w,b,'median maximum interval in ms', statistics.median(int(r['worst_us']) for r in runs)/1000)
checks=rows('states.csv')
assert len(checks)==6 and sum(int(r['bytes']) for r in checks)==24066768
assert all(int(r['differing_bytes'])==0 and int(r['ticks'])==2399 for r in checks)
assert len(data)==78 and sum(int(r['warn']) for r in data if r['build']=='patched')==0
assert sum(int(r['warn']) for r in data if r['build']=='stock')==23
print('Recorded slots, warnings and state comparison summaries agree.')
