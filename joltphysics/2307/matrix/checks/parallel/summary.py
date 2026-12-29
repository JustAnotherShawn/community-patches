"""Compare matching ordered calls. Provide the reference build first."""
import csv,hashlib,math,sys
from collections import Counter
from pathlib import Path
here=Path(__file__).resolve().parent
held='--held' in sys.argv
expected=15000 if held else 7500
first=None
for tree in (t for t in sys.argv[1:] if t!='--held'):
    if Path(tree).name!=tree or tree in {'','..'}: raise ValueError('expected single tree name')
    dest=here/tree/('held' if held else '.')
    data={pair:{'main':set(),'class':set(),'surface':set(),'zeroAxis':set()} for pair in ('cyl','cap')}
    counts={pair:Counter() for pair in data}
    worst={pair:[0,0,0] for pair in data}
    digest=hashlib.sha256()
    positions=set()
    with (dest/'cases.tsv').open() as src,(dest/'flags.tsv').open('w') as out:
        header=src.readline().rstrip().split('\t')
        out.write('\t'.join(header+['failure'])+'\n')
        for i,line in enumerate(src):
            cols=line.rstrip().split('\t')
            pair,key,rev,kind=cols[:4]; key,rev=int(key),int(rev)
            assert (pair,key,rev)==(('cap' if i//2>=expected else 'cyl'),(i//2)%expected,i%2)
            hit=int(cols[11]); exact,depth,res,a,b,n,x,y,z=map(float,cols[12:])
            digest.update(repr(cols[:11]+[cols[12]]).encode())
            positions.add((pair,*map(float,cols[4:11])))
            if kind.startswith('exact'): assert abs(exact)<1e-14
            delta=abs(depth-max(exact,0.))
            badAxis=hit and n==0 and abs(depth)>.0001
            cls=(hit and exact<-.0001) or (not hit and exact>.0001)
            primary=delta>.01 or res>.01 or not all(map(math.isfinite,(depth,res,a,b,n,x,y,z)))
            tests={'main':primary,'class':cls,'surface':max(a,b)>.01,'zeroAxis':badAxis}
            for name,flag in tests.items():
                if flag:data[pair][name].add((key,rev))
            if primary: counts[pair][kind]+=1
            worst[pair]=list(map(max,worst[pair],[delta,res,max(a,b)]))
            if any(tests.values()): out.write(line.rstrip()+'\t'+','.join(t for t,f in tests.items() if f)+'\n')
        assert len(positions)==2*expected and i+1==4*expected
    if first is None:
        first=tree; base=data; seed=digest.digest()
    assert seed==digest.digest(), "input mismatch"
    for pair,flags in data.items():
        print(tree, pair, 'calls',expected*2, ' '.join(f'{t}={len(c)}' for t,c in flags.items()), 'primary categories',dict(counts[pair]),'max depth error / residual / witness gap',' '.join(f'{x:.6g}' for x in worst[pair]))
        if first!=tree:print(f'  vs {first} fixed/new', ' '.join(f'{t}={len(base[pair][t]-c)}/{len(c-base[pair][t])}' for t,c in flags.items()))
