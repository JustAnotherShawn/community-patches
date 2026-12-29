"""Check a completed suite including a second signed-distance formulation."""
import math,sys,hashlib
from pathlib import Path
from collections import Counter
base=Path(__file__).resolve().parent
if not __debug__: raise RuntimeError("Use non-optimized Python so every check runs")
first=None
for tag in sys.argv[1:]:
    assert Path(tag).name==tag and tag not in ('','.','..')
    folder=base/tag
    data={t:set() for t in ['main','depth','residual','cylinder','sphere','closure','class','zeroaxis','nonfinite']}
    maxima=Counter()
    categories=Counter()
    digest=hashlib.sha256()
    poses=set()
    with (folder/'results.tsv').open() as inp,(folder/'flags.tsv').open('w') as flagged:
        flagged.write(next(inp).rstrip()+'\tflags\n')
        for i,line in enumerate(inp):
            fields=line.rstrip().split('\t')
            idx,scale,rev,kind=fields[:4]
            idx,scale,rev=int(idx),float(scale),int(rev)
            frame=int(fields[21])
            assert (idx,scale,rev,frame)==(i//12,[.25,1,4][(i//2)%3],i%2,(i//6)%2)
            drift,basis=map(float,fields[22:24])
            assert drift<.00001 and basis<.000001
            maxima['drift']=max(maxima['drift'],drift)
            maxima['basis']=max(maxima['basis'],basis)
            R,H,r,x,y,z,exact,hit,depth,residual,cylinder,sphere,closure,mag,nx,ny,nz=map(float,fields[4:21])
            def oracle(x,y,z):
                a=math.hypot(x,z)-R
                b=abs(y)-H
                return r-math.hypot(max(a,0),max(b,0))-min(max(a,b),0)
            assert abs(oracle(x,y,z)-exact)<1e-12
            poses.add((frame,R,H,r,x,y,z))
            digest.update(repr(fields[:11]+fields[21:]).encode())
            bad=not all(map(math.isfinite,(depth,residual,cylinder,sphere,closure,mag,nx,ny,nz)))
            if not bad:assert abs(oracle(x+nx*depth,y+ny*depth,z+nz*depth)-residual)<1e-12
            errors={'depth':abs(max(0,exact)-depth),'residual':max(0,residual),'cylinder':cylinder,'sphere':sphere,'closure':closure}
            flags={k for k,v in errors.items() if v>.01}
            for k,v in errors.items():maxima[k]=max(maxima[k],v)
            if bad:flags.add('nonfinite')
            if hit and mag==0 and abs(depth)>.0001:flags.add('zeroaxis')
            if flags.intersection(('nonfinite','depth','residual')):flags.add('main')
            if abs(exact)*scale>1e-4 and (exact>0)!=bool(hit):flags.add('class')
            if flags:
                flagged.write(line.rstrip()+'\t'+','.join(sorted(flags))+'\n')
                categories[kind,frame]+=1
            for k in flags:data[k].add((idx,scale,rev,frame))
    assert len(poses)==24000 and i+1==144000
    print(tag,'input hash',digest.hexdigest())
    if first is None:
        first=tag; reference=data; signature=digest.digest()
    assert signature==digest.digest(), (first,tag,"inputs differ")
    print(tag,'calls',i+1,'flags',len(set().union(*data.values())), 'by kind,frame',dict(categories))
    print('metrics', ' '.join(f'{k}={len(v)}' for k,v in data.items()))
    print('maximum', ' '.join(f'{k}={v:.7g}' for k,v in maxima.items()))
    if tag!=first:print('fixed/new vs', first, ' '.join(f'{k}={len(reference[k]-v)}/{len(v-reference[k])}' for k,v in data.items()))
