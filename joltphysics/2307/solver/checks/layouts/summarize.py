"""Check keyed one-step outputs, including controls and changes within the flagged set."""
from pathlib import Path
from collections import defaultdict
import csv, math, sys
d=Path(sys.argv[1] if len(sys.argv)>1 else 'data')
def read(name):
    out=defaultdict(dict)
    with (d/(name+'.tsv')).open() as src:
        rows=csv.reader(src,delimiter='\t')
        assert next(rows)=='mover layout rise_um slit_um rear_um offset_um speed reverse locked vx vy vz spin'.split()
        for mover,layout,*values in rows:
            inp=tuple(map(float,values[:7]))
            v=tuple(map(float,values[7:]))
            group=out[mover,layout]
            assert inp not in group and len(v)==4 and all(map(math.isfinite,v))
            group[inp]=v
    assert len(out)==32 and all(len(group)==3200 for group in out.values())
    return out
def kicked(k,v):
    return max(abs(v[0]-k[4]),abs(v[1]))>.01
def writer(f,header):
    w=csv.writer(f,delimiter='\t',lineterminator='\n')
    w.writerow(header.split())
    return w.writerow
def fmt(x):
    return f'{x:.9g}' if x else '0'
groups=('stock','public','s64','s65','s66','final')
scaled={'identity':'plain','uniform':'plain','stretched':'plain','mirror':'plain','invert_y':'plain','rotated':'rot_baked','grid':'grid_baked','qc_scaled':'qc_baked'}
base=read('s66')
with (d/'level.tsv').open('w') as f, (d/'comparison.tsv').open('w') as g:
    level=writer(f,'build mover layout n kicks n_rear_below kicks_rear_below max_vy max_spin')
    compare=writer(g,'before after mover layout n cleared new vy_up_gt_0.01 vy_down_gt_0.01 spin_up_gt_0.01 spin_down_gt_0.01 max_vy_increase max_spin_drop')
    for name in groups:
        a=read(name)
        assert a.keys()==base.keys()
        for (mover,l),vals in a.items():
            b=base[mover,l]
            assert vals.keys()==b.keys()
            i=[k for k in vals if k[:2]==(0,0)]
            low=[k for k in i if k[2]<0]
            assert len(i)==320 and len(low)==240
            flags={k for k in i if kicked(k,vals[k])}
            after={k for k in i if kicked(k,b[k])}
            level([name,mover,l,len(i),len(flags),len(low),len(flags.intersection(low)),fmt(max(vals[k][1] for k in i)),fmt(max(vals[k][3] for k in i))])
            if name=='s66':continue
            dif=[(b[k][1]-vals[k][1], b[k][3]-vals[k][3]) for k in i]
            compare([name,'s66',mover,l,len(i),len(flags-after),len(after-flags),sum(x>.01 for x,y in dif),sum(x<-.01 for x,y in dif),sum(y>.01 for x,y in dif),sum(y<-.01 for x,y in dif),fmt(max(x for x,y in dif)),fmt(max(-y for x,y in dif))])
with (d/'scaled.tsv').open('w') as f:
    write=writer(f,'mover wrapper baked category n changed_vs_66 changed_vs_66_over_0.01 changed_vs_baked max_dv_vs_baked max_dspin_vs_baked')
    for (mover,l),vals in a.items(): # final is last
        b=base[mover,l]
        if l not in scaled:
            assert vals==b,(mover,l)
            continue
        baked=base[mover,scaled[l]]
        assert baked.keys()==vals.keys()
        assert not any(kicked(k,v) for k,v in vals.items() if k[:2]==(0,0))
        for category,match in [('level',lambda k:k[:2]==(0,0)),('short_slit',lambda k:k[1]==50),('rise',lambda k:k[0]>0),('drop',lambda k:k[0]<0),('gap',lambda k:k[1]>100)]:
            keys=[k for k in vals if match(k)]
            dv=max(abs(vals[k][j]-baked[k][j]) for k in keys for j in range(3))
            ds=max(abs(vals[k][3]-baked[k][3]) for k in keys)
            assert max(dv,ds)<.0003 if l=='qc_scaled' else max(dv,ds)==0
            changed=sum(vals[k]!=b[k] for k in keys)
            large=sum(max(abs(vals[k][j]-b[k][j]) for j in range(4))>.01 for k in keys)
            write([mover,l,scaled[l],category,len(keys),changed,large,sum(vals[k]!=baked[k] for k in keys),fmt(dv),fmt(ds)])
