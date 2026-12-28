"""Assert fixed membership and exact error coverage using the replay outputs described in README.md."""
import json,re,sys
from pathlib import Path
folder=Path(sys.argv[1])/'replay'
checks={}
def check(label,test):
    checks[label]=bool(test)
def rows(name):
    text=(folder/(name+'.log')).read_text()
    groups=[]
    for block in text.split('==\n'):
        if '# ' not in block: continue
        check(name+str(len(groups))+'-success','# ERROR' not in block)
        values=[line.split('\t') for line in block.splitlines() if re.match(r'^-?\d+\t',line)]
        groups.append(sorted([tuple(int(x) for x in line[:2]) for line in values]))
    return groups
simple=rows('far-dates')
x=[0,1,2,3]
dates=[list(zip(x,[1,2,3,2])),list(zip(x,[2,2,3,2])),list(zip(x,[2,2,3,2]))]
for top in [2**31-1,2**63-1]:dates.append(list(zip([0,10,20,top],[1,2,3,1])))
check('date-extremes',simple==dates)
stream=rows('far-dates-streaming')
check('stream-extremes',stream==[list(zip(x,[1,1,2,2])),list(zip(x,[2,1,1,1]))])
part=(folder/'split-partition.log').read_text()
counts=[sorted((int(line.split('\t')[0]),int(line.split('\t')[2])) for line in b.splitlines() if re.match(r'^\d+\t',line)) for b in part.split('==\n') if '# ' in b]
check('nested',counts==[list(zip(x,[1,2,1,2]))]*2 and '# ERROR' not in part)
typed=[line for line in (folder/'typed.log').read_text().splitlines() if ' desc=' in line]
rejected=[s for s in typed if ': ERROR ' in s]
check('typed',len(typed)==160 and all(l.endswith(': ok') for l in typed))
print(json.dumps(checks))
sys.exit(0 if all(checks.values()) else 1)
assert all(checks.values()), checks
