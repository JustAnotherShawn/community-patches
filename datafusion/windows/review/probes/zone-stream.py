"""Forced sorted input. Expected membership is expressed as the sum of independent row bits."""
from pathlib import Path
import json, subprocess, sys
exe = Path(sys.argv[1]).resolve(strict=True)
out = Path(sys.argv[2]).resolve()
out.mkdir()
datasets = [
    ('Asia/Singapore', [-879661800000 - m*60000 for m in (1380,1365,1364,1350,1349,0)],
        '22 hours 45 minutes', [0,0,0,0,0,14], [0,0,0,0,0,15]),
    ('Pacific/Apia', [1325239200000 + h*3600000 for h in (1,2,7,13,15)],
        '12 hours', [1,3,7,15,28], [1,3,7,15,31])]
items = []
for zone,keys,far,masks,controls in datasets:
    for desc in (False,True):
        direction,side = ('DESC','FOLLOWING') if desc else ('ASC','PRECEDING')
        def expr(f):
            a,b = ('1 day',f) if desc else (f,'1 day')
            return f"sum(m) OVER (ORDER BY k {direction} NULLS LAST RANGE BETWEEN INTERVAL '{a}' {side} AND INTERVAL '{b}' {side})"
        bits = [(1<<j,x) for j,x in enumerate(keys)][::(-1 if desc else 1)]
        rows = ','.join('(%s,%s)'%t for t in bits)
        expected = [(1<<i, masks[i] or None, controls[i] or None) for i in range(len(keys))][::(-1 if desc else 1)]
        for infinite,batch in [(1,1),(1,3),(0,1),(0,32)]:
            q = f"""@stream s {batch} {infinite} k {direction} NULLS LAST | SELECT m, arrow_cast(t,'Timestamp(Millisecond, Some("{zone}"))') k FROM (VALUES {rows}) v(m,t) ORDER BY m {direction}
;;
SELECT m, {expr(far)} AS a, {expr('23 hours')} AS b FROM s
"""
            name = f"{zone.split('/')[-1]}-{direction}-{infinite}-{batch}"
            path=out/(name+'.sql')
            path.write_text(q)
            res = subprocess.run([exe,path,str(batch),'1'],text=True,capture_output=True,timeout=25)
            (out/(name+'.out')).write_text(res.stdout+res.stderr)
            got = [tuple(None if x=='null' else int(x) for x in line.split('\t@')[0].split('\t')) for line in res.stdout.splitlines() if '\t@' in line]
            ok = got==expected and res.returncode==0 and '# ERROR' not in res.stdout and 'panick' not in res.stderr and (not infinite or 'B[' in res.stdout)
            items.append(dict(name=name,ok=ok,expected=expected,got=got))
            if not ok:print(name,res.stdout[:190],res.stderr[:120])
(out/'results.json').write_text(json.dumps(items,indent=2))
print('streams',len(items),'rows',sum(len(i['got']) for i in items),'failed',sum(not i['ok'] for i in items))
sys.exit(int(not all(i['ok'] for i in items)))
