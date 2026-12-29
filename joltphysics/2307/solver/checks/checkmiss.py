"""Audit identity, geometry and callback presence on missed rounded-edge crossings."""
from pathlib import Path
import sys, math, csv
w=csv.writer(sys.stdout,delimiter='\t',lineterminator='\n')
w.writerow('wrap reduce sharp overlap_mm h_mm vx vy locked tilt min_gap_mm callbacks start_mm travel_mm end_overlap_mm'.split())
def fails(path):
    out={}
    for line in Path(path).read_text().splitlines()[1:]:
        r=list(map(float,line.split()))
        start=math.hypot(100-r[3],100-r[4])-100
        if r[2] or not r[7] or r[9]>=-.1 or start<=.1 or r[-1]>=1e-4:continue
        assert r[10]==0
        dx,dy=r[14]/.060,r[15]/.060
        end=100-math.hypot(max(0,100-r[3]-dx),max(0,100-r[4]+dy))
        out[tuple(r[:10])]=[int(r[10]),start,math.hypot(dx,dy),end]
    assert len(out)==24
    return out
cases=fails(sys.argv[1])
for p in sys.argv[2:]:
    b=fails(p)
    assert cases.keys()==b.keys(),p
for identity,vals in cases.items():
    w.writerow([f'{x:.7g}' for x in (*identity,*vals)])
