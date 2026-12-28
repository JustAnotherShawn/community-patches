"""Probe 22 via qcx. Compare both SQL spellings to independently selected row bits.
Usage: python3.12 -B opposite.py path/to/qcx fresh-output-directory
"""
from collections import Counter
from fractions import Fraction
from itertools import product
from pathlib import Path
import hashlib, json, subprocess, sys

exe = Path(sys.argv[1]).resolve(strict=True)
out = Path(sys.argv[2]).resolve()
out.mkdir()
S = 10**9
DAY = 86400*S
H = 2**63-1
M = -(2**31)
simple = [-3,-2,-1,0,0,1,2,3]
extreme = [-H-1,-H,-H+1,-9223372037,-1,0,0,1,9223372036,9223372037,H-1,H]

def interval(ns, days=0):
    return f"INTERVAL '{days} days {ns} nanoseconds'"

def decimal(val):
    return "'"+val+"'"

rows = []
def add(name, cast, keys, literals, far, near, only_subtract=False):
    # Far and near are exact offsets in units of keys. Some civil offsets
    # depend on the current instant. Never derive answers from a rounded plan.
    for desc, preceding, first in product([False,True],repeat=3):
        subtract = preceding != desc
        if only_subtract and not subtract:
            continue
        ordered = sorted(keys,reverse=desc)
        peers = [None,None,None]
        ordered = peers+ordered if first else ordered+peers
        direction = ('DESC' if desc else 'ASC')+' NULLS '+('FIRST' if first else 'LAST')
        source = ','.join(f"({i},{1<<i},{'NULL' if x is None else repr(str(x))})" for i,x in enumerate(ordered))
        registration = f"k {direction} | SELECT id,m,{cast} k FROM (VALUES {source}) v(id,m,x) ORDER BY id"
        a,b,c = literals
        forms = ([f'{a} PRECEDING AND {b} PRECEDING',f'{a} PRECEDING AND {c} FOLLOWING']
                 if preceding else [f'{b} FOLLOWING AND {a} FOLLOWING',f'{c} PRECEDING AND {a} FOLLOWING'])
        expected = []
        for i,x in enumerate(ordered):
            bits = []
            for j,y in enumerate(ordered):
                if x is None or y is None:
                    keep = x is None and y is None
                else:
                    lo = near(x) if callable(near) else near
                    keep = lo <= (x-y if subtract else y-x) <= far
                if keep:
                    bits.append(1<<j)
            expected.append([i,len(bits),sum(bits) or None])
        sql = [f"SELECT id,count(*) OVER w,sum(m) OVER w FROM s WINDOW w AS (ORDER BY k {direction} RANGE BETWEEN {form})" for form in forms]
        rows.append(dict(name=name,desc=desc,preceding=preceding,nulls_first=first,expected=expected,reg=registration,sql=sql))

for a,b in [('1.9','1.5'),('-1.1','-1.8'),('99999.4','99999.1'),('-99999.1','-99999.4'),('-1.9','-2.1')]:
    opposite = b[1:] if b.startswith('-') else '-'+b
    add(f'dec-{a}', "arrow_cast(x,'Decimal128(5,0)')", [-99999,-99998]+simple+[99998,99999],
        (decimal(a),decimal(b),decimal(opposite)),Fraction(a),Fraction(b))

def seconds(zone):
    z = 'None' if not zone else f'Some("{zone}")'
    return f"arrow_cast(arrow_cast(x,'Int64'),'Timestamp(Second, {z})')"

for a,b in [(H,H-1),(-H+1,-H),(H,H//S*S),(-1,-S+1)]:
    add(f'sec-{a}-{b}',seconds('Etc/UTC'),extreme,(interval(a),interval(b),interval(-b)),Fraction(a,S),Fraction(b,S))

# For an unzoned timestamp, a day is exactly 86400 seconds. The alternative
# spelling borrows a day so negation of the i32 minimum is never required.
for days in [M,M+1]:
    x = days*86400
    for a,b in [(S//2,S//2),(9*S//10,S//10)]:
        add(f'days-{days}-{a}',seconds(None),[x-1,x,x+1]+simple+[-x-1,-x,-x+1],
            (interval(a,days),interval(b,days),interval(DAY-b,-days-1)),x+Fraction(a,S),x+Fraction(b,S))

# A nominal 24h+0.9s to 1d+0.1s gap can actually be nonempty. Singapore's
# 1942 transition shortened the last row's civil day by 90 minutes. Apia
# skipped Dec 30 2011, so subtracting one civil day from Dec 31 returns
# the original instant under the gap policy. Only test backward shifts.
civil = (interval(DAY+900_000_000), interval(100_000_000,1), interval(-100_000_000,-1))
end = -879665400+3600
add('Singapore',seconds('Asia/Singapore'),[end-d for d in (86401,86400,83000,81001,81001,81000,0)],
    civil,Fraction(864009,10),lambda x: Fraction(810001 if x==end else 864001,10),True)
add('Apia',seconds('Pacific/Apia'),[1325239200+h*3600 for h in (1,2,2,7,13,15)],
    civil,Fraction(864009,10),Fraction(1,10),True)

print('qcx',hashlib.sha256(exe.read_bytes()).hexdigest(),flush=True)
(out/'oracle.json').write_text(json.dumps(rows,indent=2))
failures = []
for batch,stream in [(1,1),(32,0)]:
    script = out/f'cases-{batch}.sql'
    script.write_text('\n;;\n'.join(q for r in rows for q in [f"@stream s {batch} {stream} "+r['reg'],*r['sql']])+'\n')
    p = subprocess.run([exe,script,str(batch),'1'],capture_output=True,text=True,timeout=120)
    script.with_suffix('.log').write_text(p.stdout+p.stderr)
    p.check_returncode()
    blocks = p.stdout.split('==\n')
    assert len(blocks)==3*len(rows)+1 and 'panick' not in p.stderr.lower()
    summary = Counter()
    for i,r in enumerate(rows):
        for step,label in [(1,'original'),(2,'opposite')]:
            data = blocks[3*i]+blocks[3*i+step]
            got = [[None if v=='null' else int(v) for v in line.split('\t@')[0].split('\t')]
                   for line in data.splitlines() if '\t@' in line]
            err = [line for line in data.splitlines() if '# ERROR' in line]
            reason = 'error' if err else 'wrong' if sorted(got)!=r['expected'] else 'unbounded-plan' if stream and 'B[' not in data else None
            if reason:
                summary[(r['name'],label,reason)] += 1
                failures.append(dict(index=i,batch=batch,form=label,reason=reason,error=err,got=got,**r))
    print(batch,len(rows)*2,'checks',sum(summary.values()),'failures',dict(summary),flush=True)
(out/'failures.json').write_text(json.dumps(failures,indent=2))
sys.exit(bool(failures))
