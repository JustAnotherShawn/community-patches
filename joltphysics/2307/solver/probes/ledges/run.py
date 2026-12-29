"""Run ledge controls on one or more trusted macOS Release builds. Preserve all raw rows."""
import math
import os
from pathlib import Path
import subprocess
import sys

here = Path(__file__).resolve().parent
out = Path(sys.argv[1]).resolve()
builds = [Path(name).resolve() for name in sys.argv[2:]]
assert builds and len(set(b.name for b in builds)) == len(builds)
out.mkdir(parents=True, exist_ok=False)
env = {k:v for k,v in os.environ.items() if k not in ('SPEC', 'TIGHT')}
for name in ('reach_wrapper', 'reach_mult'):
    subprocess.run([sys.executable, '-B', here.parent/'build.py', out/name,
                    here/(name+'.cpp'), *builds], check=True)

def rows(exe, dest, options, expected):
    with dest.open('xb') as f:
        subprocess.run([exe], stdout=f, env=env | options, check=True)
    data = [list(map(float, line.split())) for line in dest.read_text().splitlines()[1:]]
    assert len(data) == expected and all(math.isfinite(x) for r in data for x in r)
    return data

def end_gap(row):
    dx = max(0, 100-row[3]-row[-3]*1000/60)
    dy = max(0, 100-row[4]+row[-2]*1000/60)
    return math.hypot(dx,dy)-100

def sharp_error(r):
    vx, vy = r[14:16]
    if r[3] < 0:
        vx = min(vx, -r[3]*.060)
    else:
        vy = max(vy, r[4]*.060)
    return max(abs(r[16]-vx), abs(r[17]-vy))

first = None
print('build mode clear false_impulses crossings missed penetration_over_0.1mm sharp sharp_wrong max_sharp_delta multi early overlap_over_0.1mm max_overlap_mm'.replace(' ', '\t'))
for b in builds:
    for name,options in [('default', {}), ('spec25', {'SPEC':'.025'}), ('tight', {'TIGHT':'1'})]:
        dest = out/b.name/name
        dest.mkdir(parents=True)
        one = rows(out/'reach_wrapper'/b.name, dest/'ledge.txt', options, 36960)
        multi = rows(out/'reach_mult'/b.name, dest/'multi.txt', options, 6048)
        config = ([r[:10] for r in one], [r[:7] for r in multi])
        if first is None:
            first = config
        assert config == first
        clear = [r for r in one if not r[2] and r[9]>1]
        sharp = [sharp_error(r) for r in one if r[2]]
        hits = [r for r in one if not r[2] and r[7] and r[9]<-.1 and math.hypot(100-r[3],100-r[4])>100.1]
        assert (len(clear), len(hits), len(sharp)) == (12856,6648,2400)
        print(b.name,name,len(clear),sum(r[-1]>1e-4 for r in clear),len(hits),
              sum(r[-1]<1e-4 for r in hits),sum(end_gap(r)<-.1 for r in hits),
              len(sharp),sum(e>1e-4 for e in sharp),f'{max(sharp):.8g}',len(multi),
              sum(r[-2]>1 for r in multi),sum(r[-1]<-.1 for r in multi),
              -min(r[-1] for r in multi),sep='\t',flush=True)
