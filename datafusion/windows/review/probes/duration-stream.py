"""Inclusive, same-side elapsed endpoints. The near one rounds past the input field's capacity."""
from pathlib import Path
from itertools import product
import json,subprocess,sys
exe = Path(sys.argv[1]).resolve(strict=True)
out = Path(sys.argv[2]).resolve()
out.mkdir()
res=[]
limit=(1<<63)-1
# Bind an elapsed-only duration against a slightly wider interval.
# The far endpoint uses calendar days in a fixed named zone. A UTC alias
# triggers the planner's named-zone rounding path without an actual clock change.
day = 86_400_000_000_000
for (u,unit),desc,subtract,(batch,inf) in product(
        [('Second',10**9),('Millisecond',10**6),('Microsecond',10**3)],
        (False,True),(False,True),[(1,1),(3,1),(32,0)]):
    at=limit//unit
    vals=[-1,0,1,at-1,at,at+1,at+1,at+2,at+3,at+4,at+5]
    order='DESC' if desc else 'ASC'
    first = 'PRECEDING' if subtract != desc else 'FOLLOWING'
    far=(at+3)*unit
    days,ns=divmod(far,day)
    endpoints = [f"INTERVAL '{days} days {ns} nanoseconds'", f"INTERVAL '{limit} nanoseconds'"]
    if first=='FOLLOWING':endpoints.reverse()
    rows = ','.join(f'({x},{1<<i})' for i,x in enumerate(vals))
    q=f"""@stream s {batch} {inf} k {order} NULLS LAST | SELECT m, arrow_cast(t,'Timestamp({u}, Some("Etc/UTC"))') k FROM (VALUES {rows}) v(t,m) ORDER BY t {order},m
;;
SELECT m,sum(m) OVER (ORDER BY k {order} NULLS LAST RANGE BETWEEN {endpoints[0]} {first} AND {endpoints[1]} {first}) FROM s
"""
    path=out/f'{u}-{order}-{first}-{batch}.sql'
    path.write_text(q)
    r=subprocess.run([exe,path,str(batch),'1'],text=True,capture_output=True,timeout=20)
    path.with_suffix('.out').write_text(r.stdout+r.stderr)
    expected = [(1<<i, sum(1<<j for j,y in enumerate(vals) if limit <= (x-y if subtract else y-x)*unit <= far) or None) for i,x in enumerate(vals)]
    got = sorted(tuple(None if v=='null' else int(v) for v in line.split('\t@')[0].split('\t')) for line in r.stdout.splitlines() if '\t@' in line)
    ok = got==expected and r.returncode==0 and '# ERROR' not in r.stdout and 'panick' not in r.stderr.lower() and (not inf or 'B[' in r.stdout)
    res.append(dict(case=path.name,ok=ok,expected=expected,got=got))
    if not ok:print(path.name,r.stdout[:200],r.stderr[:90])
(out/'results.json').write_text(json.dumps(res,indent=2))
print(len(res),'cases',sum(len(x['got']) for x in res),'rows',sum(not x['ok'] for x in res),'failures')
sys.exit(int(not all(x['ok'] for x in res)))
