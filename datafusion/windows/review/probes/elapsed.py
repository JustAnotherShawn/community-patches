"""Compare bounded windows with exact integer distances in nanoseconds.
Usage: python3.12 -B elapsed.py path/to/qc new_results_tag
"""
import hashlib
from itertools import product
import json
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parent
exe = Path(sys.argv[1]).resolve(strict=True)
tag = sys.argv[2]
assert Path(tag).name == tag and tag not in ("", ".", "..")
out = Path.cwd() / tag
out.mkdir()
H = 2**63 - 1
DAY = 86_400 * 10**9
cases = []
types = [('Date32', DAY), ('Date64', DAY)]
types += [(f'Timestamp({u}, None)', n) for u,n in [('Second',10**9),('Millisecond',10**6),('Microsecond',1000)]]
types += [(f'Timestamp(Second, Some("{z}"))', 10**9) for z in ['UTC', '+10:00','-07:00']]
types += [(f'Timestamp({u}, Some("{z}"))',n) for u,n in [('Second',10**9),('Millisecond',10**6),('Microsecond',1000)] for z in ['Australia/Melbourne','Pacific/Apia','Etc/UTC']]
plus = f"INTERVAL '{H} nanoseconds'"
minus = f"INTERVAL '-{H} nanoseconds'"
rules = [
    (plus+' FOLLOWING AND UNBOUNDED FOLLOWING', lambda d: d >= H),
    (minus+' PRECEDING AND UNBOUNDED FOLLOWING', lambda d: d >= H),
    ('UNBOUNDED PRECEDING AND '+plus+' PRECEDING', lambda d: d <= -H),
    ('UNBOUNDED PRECEDING AND '+minus+' FOLLOWING', lambda d: d <= -H),
    ('CURRENT ROW AND '+plus+' FOLLOWING', lambda d: 0 <= d <= H),
]
for (typ, unit), desc, dictionary in product(types, [False,True], [False,True]):
    a = H // unit
    keys = [0,1,a,a+1,0,a+1,-1]
    args = ', '.join(f'({1<<i},{x})' for i,x in enumerate(keys))
    cast = "arrow_cast(CAST(x AS INT),'Date32')" if typ.startswith('Date') else 'x'
    if typ != 'Date32':
        cast = f"arrow_cast({cast},'{typ}')"
    if dictionary:
        cast = f"arrow_cast({cast},'Dictionary(Int8, {typ})')"
    sort = 'DESC' if desc else 'ASC'
    expr = ',\n'.join(f'sum(m) OVER (ORDER BY t {sort} RANGE BETWEEN {bound}) AS r{j}' for j,(bound,_) in enumerate(rules))
    sql = f'SELECT m, {expr} FROM (SELECT m, {cast} AS t FROM (VALUES {args}) v(m,x)) ORDER BY m'
    expected = []
    for i,key in enumerate(keys):
        def mask(test):
            # Every row has a distinct bit, including peers.
            return sum(1<<j for j,x in enumerate(keys) if test((x-key)*unit*(-1 if desc else 1))) or None
        expected.append([1<<i]+[mask(test) for _,test in rules])
    cases.append(dict(typ=typ, desc=desc, dictionary=dictionary, sql=sql, expected=expected))
for idx,(bound,_) in enumerate(rules[:2]):
    bound = bound.replace("INTERVAL '", "INTERVAL '1 day ")
    sql = f"""SELECT count(*) OVER (ORDER BY t RANGE BETWEEN {bound}) AS n FROM
    (SELECT arrow_cast(x,'Timestamp(Second, Some("Australia/Melbourne"))') AS t FROM (VALUES (0),(1),(9223372036),(9223372037)) v(x))"""
    cases.append(dict(typ='Melbourne mixed',sql=sql,expected=([[0]] * 4 if idx==0 else [[2],[2],[0],[0]])))
path = out/'cases.sql'
path.write_text(';\n'.join(c['sql'] for c in cases)+'\n')
(out/'expected.json').write_text(json.dumps(cases,indent=2))
print(exe,hashlib.sha256(exe.read_bytes()).hexdigest())
failed = []
for batch, parts in ((1,1),(8192,3)):
    p = subprocess.run([exe,'sql',path,str(batch),str(parts)],capture_output=True,text=True,cwd=out,timeout=90)
    (out/f'{batch}.log').write_text(p.stdout+p.stderr)
    p.check_returncode()
    results = []
    for line in p.stdout.splitlines():
        if line.startswith('# '):
            results.append(line if line.startswith('# ERROR') else [])
        elif line.strip():
            results[-1].append([None if s=='null' else int(s) for s in line.split('\t')])
    assert len(results)==len(cases), (len(results),len(cases))
    before = len(failed)
    for idx,(case,actual) in enumerate(zip(cases,results)):
        expect = case['expected']
        ok = (isinstance(actual,str) and expect in actual) if isinstance(expect,str) else actual == expect
        if not ok:
            failed.append(dict(batch=batch,idx=idx,actual=actual,**case))
    print(batch, len(cases), 'queries,',len(failed)-before,'failed')
(out/'failed.json').write_text(json.dumps(failed,indent=2))
if failed:
    print(json.dumps(failed[0]))
    sys.exit(1)
