"""Compare thresholds and preserve every newly flagged input. Pass SCREEN_DIR BUILD pairs."""
import csv
from pathlib import Path
import sys
from diff import load

def collect(folder, build):
    folder = Path(folder)
    files = sorted(folder.glob(build+'-*.log'))
    assert len(files)==22,(build,len(files))
    flags, counts = {}, {}
    for path in files:
        name, seed = path.stem[len(build)+1:].rsplit('-', 1)
        data, n = load(path)
        counts[name, seed] = n
        for (layout, case), line in data.items():
            flags[name, seed, layout, case] = line
    assert len(counts)==22 and sum(counts.values())==51744
    return flags, counts

def peak(s):
    return float(s.split('peak ')[1].split()[0])

def subsets(d):
    return {'flag':set(d), 'timeout':{k for k,v in d.items() if 'did not arrive' in v},
            'peak_over_20mm':{k for k,v in d.items() if peak(v)>20}}

dest = Path(sys.argv[1])
pairs = list(zip(sys.argv[2::2],sys.argv[3::2],strict=True))
assert len(pairs)>=2
b, counts = collect(*pairs[-1])
new = subsets(b)
with dest.open('x') as f:
    out=csv.writer(f, delimiter='\t',lineterminator='\n')
    out.writerow('baseline measure test seed layout case before after'.split())
    print('before after measure count old current cleared new'.replace(' ','\t'))
    for folder, label in pairs[:-1]:
        a, total = collect(folder,label)
        assert total==counts
        for kind, old in subsets(a).items():
            cur = new[kind]
            print(label,pairs[-1][1],kind,sum(counts.values()),len(old),len(cur),len(old-cur),len(cur-old),sep='\t')
            for key in sorted(cur-old):
                out.writerow([label,kind,*key,a.get(key,'no flag'),b[key]])
