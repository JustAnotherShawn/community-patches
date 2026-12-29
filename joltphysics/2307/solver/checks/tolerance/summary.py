"""Compare the same path on a narrow floor and a wider one, in front-contact steps only."""
import sys,math,collections
def group(path):
    rows={}
    for line in open(path).read().splitlines()[1:]:
        w,*key,x,y=map(float,line.split())
        rows[w,tuple(key)]=x,y
    assert len(rows)==26880 and all(math.isfinite(v) for r in rows.values() for v in r)
    return rows
print('build width_half_m rise_um slit_um n diff_from_1m_gt_0.001 max_velocity_delta_m_s no_effect_within_0.01'.replace(' ','\t'))
for arg in sys.argv[1:]:
    tag,path=arg.split('=',1)
    rows=group(path)
    groups=collections.defaultdict(list)
    for (w,key),v in rows.items():
        ref=rows[1.,key]
        groups[w,round(key[1]*1e6),round(key[2]*1e6)].append((max(abs(a-b) for a,b in zip(ref,v)),abs(v[0]-key[4])<=.01 and abs(v[1])<=.01))
    for g,items in sorted(groups.items()):
        assert len(items)==80
        print(tag,*g,len(items),sum(d>.001 for d,s in items),max(d for d,s in items),sum(s for d,s in items),sep='\t')
