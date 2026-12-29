"""Replay close contacts against a trusted local Jolt Release build on Apple Silicon."""
from pathlib import Path
import argparse, subprocess, sys, math, csv

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('build',type=Path)
parser.add_argument('output',type=Path)
parser.add_argument('--control',action='store_true',help='Run the three target checks on pre-repair trees and keep expected failures.')
args=parser.parse_args()
src=Path(__file__).resolve().parent
build=args.build.resolve()
out=args.output.resolve()
out.mkdir(parents=True,exist_ok=False)

def run(stem,*params,ext='txt'):
    subprocess.run([sys.executable,'-B',src/'build.py',out/'bin',src/(stem+'.cpp'),build],check=True)
    with (out/(stem+'.'+ext)).open('x') as f:
        rc=subprocess.run([out/'bin'/build.name,*params],stdout=f).returncode
    if rc and (not args.control or rc not in {'winner':(1,), 'lens-winner':range(1,11), 'ranking':(1,2)}[stem]):
        raise SystemExit(f'{stem} returned {rc}')
    print(f'{stem}: exit {rc}',flush=True)

for probe in ['winner','lens-winner','ranking']:
    run(probe)
if args.control:
    sys.exit(0)

run('cap',ext='tsv')
with (out/'caps.tsv').open('x') as f:
    subprocess.run([sys.executable,'-B',src/'tally.py',out],stdout=f,check=True)
with (out/'caps.tsv').open() as f:
    rows=list(csv.DictReader(f,delimiter='\t'))
    last=rows[-1]
    if last['count']!='27360' or any(int(last[k]) for k in ('miss','extra','wrong','outside_over_5um','depth_off_over_5um','point_off_over_5um')):
        raise SystemExit('Unexpected cap result. Inspect cap.tsv.')
run('skew')
with (out/'skew.txt').open() as f:
    records=[list(map(float,line.split())) for line in f]
if len(records)!=10800 or any(len(r)!=13 or not all(map(math.isfinite,r)) or r[-1] for r in records):
    raise SystemExit('Unexpected ridge result. Inspect skew.txt.')
with (out/'ridges.tsv').open('x') as f:
    print('cases','flags','max_point_um','max_depth_um','max_axis_error',sep='\t',file=f)
    print(len(records),0,max(r[10] for r in records),round(max(abs(r[9]-r[8]) for r in records),6),max(r[11] for r in records),sep='\t',file=f)
run('valence','100')
