"""Run the flat subset of the subdivided test and count screening flags by convex radius."""
from pathlib import Path
import os,sys,re,subprocess as sp
from collections import Counter
env={k:v for k,v in os.environ.items() if k not in 'FIXED TRACE REVERSE HEIGHTS TILT MODE PITCH SPEC FROM TO SHARP KIN SUB WIDTH MTOL SLOP STEPS MU LEAD DROPMM'.split()}|dict(LOCK='1',SUB='3',SHOW='100000',HEIGHTS='0 0 0 0')
print('build seed reversed judged flags radius0 radiusPositive stopped arrivalsLow'.replace(' ','\t'))
for path in sys.argv[1:]:
    b=Path(path).resolve()
    for seed in (1,2,101,112):
        for rev in (1,0):
            rows=sp.check_output([b,'240',str(seed+131*8)],text=True,env=env|({'REVERSE':'1'} if rev else {})).splitlines()
            assert len(rows)>0 and 'judged 240 ' in rows[-1]
            flags=rows[:-1]
            sharp=sum(float(re.search(' cr ([.0-9]+) ',s)[1])==0 for s in flags)
            stopped=sum('did not arrive' in s for s in flags)
            low=sum('did not arrive' not in s and float(re.search(' end ([-.0-9]+) mm',s)[1]) < -0.1 for s in flags)
            print(b.name,seed,rev,240,len(flags),sharp,len(flags)-sharp,stopped,low,sep='\t')
