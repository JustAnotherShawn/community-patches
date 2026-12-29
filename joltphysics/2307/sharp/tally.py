"""Summarise one or more cap.tsv logs in probe.py output directories."""
import sys,csv,math
from pathlib import Path
def read(path):
    cases={}
    with path.open() as f:
        for r in csv.DictReader(f,delimiter='\t'):
            k=(int(r['sides']),int(r['case']))
            assert k not in cases and float(r['depth_um'])>.7 and float(r['margin_um'])>.5
            assert all(math.isfinite(float(v)) for v in r.values())
            cases[k]=r
    assert len(cases)==27360
    return cases
print('build\tsides\treturned\tcount\tmin_margin_um\tmiss\textra\twrong\toutside_over_5um\tdepth_off_over_5um\tpoint_off_over_5um\tmax_point_um\tmax_depth_um')
baseline=None
for arg in sys.argv[1:]:
    folder=Path(arg)
    cases=read(folder/'cap.tsv')
    if baseline is None: baseline=cases
    assert list(baseline)==list(cases)
    for k,r in cases.items():
        for name in ('depth_um','edge','margin_um','tilt_rad','skew_rad'):assert baseline[k][name]==r[name]
    for n in sorted(set(k[0] for k in cases))+[0]:
        d=[r for k,r in cases.items() if not n or n==k[0]]
        counts=[sum(int(r[k]) for r in d) for k in ('miss','extra','wrong')]
        outside=sum(max(float(r['outside_a_um']),float(r['outside_b_um']))>5 for r in d)
        depth=[float(r['depth_error_um']) for r in d]
        point=[float(r['point_error_um']) for r in d]
        print(folder.name,n or 'all',d[0]['returned'] if n else '-',len(d),min(float(r['margin_um']) for r in d),*counts,outside,sum(v>5 for v in depth),sum(v>5 for v in point),max(point),max(depth),sep='\t')
