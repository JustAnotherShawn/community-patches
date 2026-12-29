from collections import Counter
from pathlib import Path
import sys
def read(f):
    h,*lines=Path(f).read_text().splitlines()
    keys=h.split()
    return [dict(zip(keys,map(float,l.split()),strict=True)) for l in lines]
xs=sys.argv[1:] or ['wrapper/'+k+'.txt' for k in ('r8stock-release','full-release','fixed-release','arc')]
b=read(xs[0])
def yr(r):
    return r["delta"]>1e-4
def sharp(r):
    vx,vy=r['free_vx'],r['free_vy']
    if r['overlap_mm']<0:vx=min(vx,-r['overlap_mm']*.060)
    else:vy=max(vy,r['h_mm']*.060)
    return max(abs(r["actual_vx"]-vx),abs(r["actual_vy"]-vy))
for f in xs:
    print(f)
    rows=read(f)
    for w in (0,1):
        for flag in (0,1):
            raw=[(u,r) for u,r in zip(b,rows,strict=True) if r['wrap']==w and r['reduce']==flag]
            assert all(list(u.values())[:10]==list(r.values())[:10] for u,r in raw)
            out=[(u,r) for u,r in raw if not r['sharp'] and r['min_gap_mm']>1]
            controls=[(u,r) for u,r in raw if r['sharp']]
            hits=[(u,r) for u,r in controls if r["min_gap_mm"]<1e-5]
            changed=[(u,r) for u,r in controls if u!=r]
            t=[(u,r) for u,r in controls if sharp(r)>1.e-4]
            print('wrap',w,'reduce',flag, 'free',len(out),'bad',sum(yr(r) for u,r in out),'new',sum(not yr(u) and yr(r) for u,r in out),'sharp',len(controls),'hit',len(hits),'changed',len(changed),'bad',len(t),'worst',max(sharp(r) for u,r in controls))
            if t and 'TRACE' in sys.argv: print(t[0])
