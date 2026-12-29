"""Compare skew.cpp / oblique.cpp outputs by case, including no-impulse controls."""
from pathlib import Path
import csv,sys,math
def load(name,label):
    rows=[{k:float(v) for k,v in row.items()} for row in csv.DictReader(Path(name).open(),delimiter='\t')]
    assert all(math.isfinite(v) for row in rows for v in row.values()),label
    return rows
def index(rows,end):
    keys=list(rows[0]); return [tuple(row[k] for k in keys[:keys.index(end)+1]) for row in rows]
first=None
print('build clear false_impulses max_false_dv real_hits missed parallel max_turn_rad_s oblique_clear_50mm false_50mm oblique_clear_1mm false_1mm max_oblique_false_dv changed_axis false_changed_axis'.replace(' ','\t'))
for tag in sys.argv[1:]:
    r=load(tag+'.tsv',tag)
    o=load('oblique-'+tag+'.tsv',tag)
    ids=index(r,'travel_mm'),index(o,'lower_bound_mm')
    if first is None:first=ids
    assert ids==first and len(set(ids[0]))==6336 and len(set(ids[1]))==16896
    clear=[x for x in r if x['gap_mm']>x['travel_mm']]
    crossing=[x for x in r if x['gap_mm']<x['travel_mm']]
    parallel=[x for x in crossing if x['tilt_rad']==0 and x['side_rad']==0]
    wide=[x for x in o if x['lower_bound_mm']>.1 and x['radius_mm']==50]
    thin=[x for x in o if x['lower_bound_mm']>.1 and x['radius_mm']==1]
    changed=[x for x in thin+wide if x['chosen_vs_alt']<.001 and x['chosen_vs_n']>.01]
    assert tuple(map(len,(clear,crossing,parallel,wide,thin)))==(3168,3168,96,6864,1056)
    def impulses(group): return sum(x['delta_v']>1e-4 for x in group)
    def worst(group): return max(x['delta_v'] for x in group)
    print(tag,len(clear),impulses(clear),worst(clear),len(crossing),len(crossing)-impulses(crossing),len(parallel),max(x['turn'] for x in parallel),len(wide),impulses(wide),len(thin),impulses(thin),worst(thin+wide),len(changed),impulses(changed),sep='\t')
