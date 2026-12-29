"""Summarize the listener and sensor probe. A cache flag of 1 requests Jolt's body-pair cache."""
import csv, math, sys
from pathlib import Path
from collections import defaultdict

def read(path):
    tests=defaultdict(list)
    with path.open() as f:
        for row in csv.DictReader(f, delimiter='\t'):
            r={k: (v if k in ('scene','mode') else float(v)) for k,v in row.items()}
            key=(r['scene'],r['mode'],r['reduce'],r['reverse'],r['warm'],r['cache'],r['speed'])
            line=tests[key]
            assert len(line)==r['tick']
            assert all(math.isfinite(v) for v in r.values() if isinstance(v,float))
            line.append(r)
    assert len(tests)==2672 and sum(map(len,tests.values()))==36672
    return tests
def peak(values):
    return max(map(abs,values),default=0)
def calc(tests):
    rows=[r for line in tests.values() for r in line]
    def get(**opts):
        return [line for line in tests.values() if all(line[0][k]==v for k,v in opts.items())]
    out=dict(trials=len(tests),updates=len(rows),max_impulse_error_m_s=peak(r['residual'] for r in rows))
    for event in ('add','persist','remove','solved'):
        out[event]=int(sum(r[event] for r in rows))
    for mode in ('allSensors','bodySensor'):
        subset=[r for r in rows if r['mode']==mode]
        out[mode+'_callbacks']=int(sum(r['add']+r['persist'] for r in subset))
        out[mode+'_solved']=int(sum(r['solved'] for r in subset))
    for mode in ('sensorB','massB','lateB','toggleB','rejectB'):
        for reduce in (1,0):
            lines=get(scene='plate',mode=mode,reduce=reduce)
            assert len(lines)==8
            start={'lateB':3,'toggleB':1}.get(mode,0)
            out[mode+('_ok_8' if reduce else '_off_ok_8')]=sum(all(abs(r['y']-(0.25 if r['tick']<start else 0.249))<1e-5 for r in line) for line in lines)
    out['worst_plate_sink_mm']=1000*max(max(0,0.249-r['y']) for mode in ('sensorB','massB','lateB','toggleB') for line in get(scene='plate',mode=mode,reduce=1) for r in line)
    key=['x','y','vx','vy','wx','wy']
    def distance(a,b):return peak(x[k]-y[k] for x,y in zip(a,b,strict=True) for k in key)
    out['material_pairs']=len(get(mode='listener'))
    out['material_diff']=sum(distance(line,tests[s,'combine',d,i,w,c,v])>0 for (s,m,d,i,w,c,v),line in tests.items() if m=='listener')
    def seam(scene,mode,reverse):
        return get(scene=scene,mode=mode,reduce=1,reverse=reverse,warm=1,cache=1,speed=5)[0]
    for i in (0,1):
        out[f'mu_final_vx_order{i}']=seam('wide','listener',i)[-1]['vx']
        out[f'B_sensor_min_y_order{i}']=min(r['y'] for r in seam('wide','sensorB',i))
    out['level_72_slowed_or_kicked']=sum(any(abs(r['vx']-v)>1e-4 or abs(r['vy'])>1e-4 for r in line[int(s=='skip'):]) for (s,m,d,i,w,c,v),line in tests.items() if m=='observe' and s in ('wide','grid','skip') and d and v>=0.45)
    out['slow_24_end_vx_under_0.001']=sum(abs(line[-1]['vx'])<0.001 for (s,m,d,i,w,c,v),line in tests.items() if m=='observe' and s in ('wide','grid','skip') and d and v==0.03)
    fast_skip=[line for (s,m,d,i,w,c,v),line in tests.items() if s=='skip' and m=='observe' and d and v>=0.45]
    out['skip_24_removed']=sum(x[0]['oblique']==4 and x[1]['remove']==1 and x[1]['delivered']==3 and x[1]['validated']==7 for x in fast_skip)
    out['skip_24_readded']=sum(x[0]['oblique']==4 and x[1]['remove']==1 and x[1]['delivered']==3 and x[2]['add']>0 and int(x[2]['delivered'])&4!=0 for x in fast_skip)
    for label,select in [('all',lambda m: True),('no_pulse',lambda m: m!='pulse'),('observe',lambda m: m=='observe')]:
        pairs=[(line,tests[s,m,d,i,0,c,v]) for (s,m,d,i,w,c,v),line in tests.items() if s=='skip' and select(m) and d and w and v>=0.45 and line[1]['remove']==1 and line[1]['delivered']==3]
        out[label+'_warm_pairs']=len(pairs)
        out[label+'_warm_max_v_delta_m_s']=peak(x[k]-y[k] for a,b in pairs for x,y in zip(a,b,strict=True) for k in ('vx','vy'))
        out[label+'_warm_max_pos_delta_mm']=1000*peak(x[k]-y[k] for a,b in pairs for x,y in zip(a,b,strict=True) for k in ('x','y'))
    for mode in ('observe','brake','bounce'):
        out['edge_max_yaw_roll_'+mode]=peak(r[k] for line in get(scene='edge',mode=mode) for r in line for k in ('wx','wy'))
    return out

src=Path(sys.argv[1]);dest=Path(sys.argv[2]);dest.mkdir(exist_ok=True)
values={}
traces=[]
for p in sorted(src.glob('*.tsv')):
    tests=read(p)
    values[p.stem]=calc(tests)
    for (s,m,d,i,w,c,v),line in tests.items():
        if s=='skip' and m=='pulse' and d and not i and v==0.45:
            for r in line:traces.append(dict(build=p.stem,**r))
        if (d,w,c)!=(1,1,1):continue
        if ((s=='plate' and m in ('sensorB','lateB','toggleB')) or (s=='wide' and m in ('sensorB','listener') and v==5) or (s=='skip' and m=='observe' and v in (0.03,5)) or (s=='edge' and m=='bounce' and v==6)):
            for r in line:traces.append(dict(build=p.stem,**r))
with (dest/'summary.tsv').open('w') as f:
    w=csv.writer(f,delimiter='\t',lineterminator='\n')
    w.writerow(['measure',*values])
    for k in next(iter(values.values())):w.writerow([k,*[v[k] for v in values.values()]])
with (dest/'traces.tsv').open('w') as f:
    w=csv.DictWriter(f,fieldnames=traces[0].keys(),delimiter='\t',lineterminator='\n')
    w.writeheader();w.writerows(traces)
