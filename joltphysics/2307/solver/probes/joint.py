"""Paired table for two compiled joint.cpp probes."""
from collections import defaultdict
import subprocess,sys
from pathlib import Path
def read(b):
    lines=subprocess.check_output([Path(b).resolve()],text=True).splitlines()
    assert len(lines)==7681
    return [list(map(float,r.split())) for r in lines[1:]]
def flag(r):
    return abs(r[4]-r[7])>.01 or abs(r[8])>.01
groups=defaultdict(list)
for a,b in zip(read(sys.argv[1]),read(sys.argv[2]),strict=True):
    assert a[:7]==b[:7]
    groups[a[1],a[2]].append((a,b))
print('step_m gap_m trials changed before_speed_flags after_speed_flags max_vy_before max_vy_after'.replace(' ','\t'))
for (step,gap),rows in sorted(groups.items()):
    print(step,gap,len(rows),sum(a!=b for a,b in rows),sum(flag(a) for a,b in rows),sum(flag(b) for a,b in rows),max(abs(a[8]) for a,b in rows),max(abs(b[8]) for a,b in rows),sep='\t')
