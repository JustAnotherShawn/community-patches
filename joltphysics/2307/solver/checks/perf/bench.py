"""Time active single-axis plates, toggling only a passive listener."""
import csv,subprocess as sp,sys,statistics as st
from pathlib import Path
bins=[Path(x).resolve() for x in sys.argv[1:]]
rows={}
for i in range(8):
    for b in bins[i%len(bins):]+bins[:i%len(bins)]:
        lines=sp.check_output([b],text=True).splitlines()
        assert len(lines)==6
        for r in lines:
            listener,tiles,us,calls=r.split()
            if i:
                rows.setdefault((b.name,listener,tiles,calls),[]).append(float(us))
w=csv.writer(sys.stdout,delimiter='\t',lineterminator='\n')
w.writerow('build observer tiles_per_plate validations_per_step median_us min_us max_us samples_us'.split())
for key,v in rows.items():
    assert len(v)==7
    w.writerow([*key,st.median(v),min(v),max(v),','.join(map(str,v))])
