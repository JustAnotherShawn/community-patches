"""Sub-tick order checks using exact fractions. Preserve duplicate NULL peers."""
import json
from fractions import Fraction
from pathlib import Path
from itertools import product
import subprocess,sys
exe=Path(sys.argv[1]).resolve(strict=True)
out=Path(sys.argv[2]).resolve()
out.mkdir()
tests=[]
for desc,side,inf in product((False,True),('PRECEDING','FOLLOWING'),(0,1)):
    order='DESC' if desc else 'ASC'
    batch=1 if inf else 16
    for tag,cast,ratio,pairs in [
        ('decimal','CAST(x AS DECIMAL(6,1))',10,[('0.04','0.04'),('0.07','0.03'),('0.04','0.01'),('3e-2','0.020'),('-0.01','-4e-2'),('0.1','0.1')]),
        ('seconds',"""arrow_cast(x,'Timestamp(Second, Some("Australia/Melbourne"))')""",1,[('0.5','0.5'),('0.7','0.3'),('1','1')]),
        ('date',"""arrow_cast(CAST(x AS INT),'Date32')""",1,[('0.5','0.5'),('0.75','0.25'),('1','1')])]:
        keys=[-1,0,0,1,2,None,None]
        if desc:keys=keys[:5][::-1]+keys[5:]
        rows=','.join(f"({i},{1<<i},{x if x is not None else 'NULL'})" for i,x in enumerate(keys))
        reg=f"@stream s {batch} {inf} t {order} NULLS LAST | SELECT i,bit,{cast} t FROM (VALUES {rows}) v(i,bit,x) ORDER BY i"
        def lit(x):
            if tag=='decimal':return chr(39)+x+chr(39) if x.startswith('-') else x
            return f"INTERVAL '{int(Fraction(x)*(86400 if tag=='date' else 1)*1000)} milliseconds'"
        for far,near in pairs:
            a,b=(far,near) if side=='PRECEDING' else (near,far)
            frame=f"ORDER BY t {order} NULLS LAST RANGE BETWEEN {lit(a)} {side} AND {lit(b)} {side}"
            sql=f"SELECT i,count(*) OVER w,sum(bit) OVER w,first_value(bit) OVER w FROM s WINDOW w AS ({frame})"
            sign=(1 if side=='FOLLOWING' else -1)*(-1 if desc else 1)
            expect=[]
            for i,x in enumerate(keys):
                selected=[j for j,y in enumerate(keys) if (y is None if x is None else y is not None and Fraction(near) <= (y-x)*sign <= Fraction(far))]
                expect.append([i,len(selected),sum(1<<j for j in selected) or None,1<<selected[0] if selected else None])
            tests.append((f'{tag}-{far}-{near}-{order}-{side}-{inf}',reg,sql,batch,expect))
results=[]
for batch in [1,16]:
    group=[i for i in tests if i[3]==batch]
    f=out/f'cases-{batch}.sql'
    f.write_text('\n;;\n'.join(q for _,reg,sql,_,_ in group for q in [reg,sql])+'\n')
    r=subprocess.run([exe,f,str(batch),'1'],text=True,capture_output=True,timeout=150)
    f.with_suffix('.log').write_text(r.stdout+r.stderr)
    assert r.returncode==0 and 'panick' not in r.stderr
    blocks=r.stdout.split('==\n')
    assert len(blocks)==len(group)*2+1
    for j,(name,reg,sql,_,exp) in enumerate(group):
        data=blocks[j*2]+blocks[j*2+1]
        got=[[None if v=='null' else int(v) for v in row.split('\t@')[0].split('\t')] for row in data.splitlines() if '\t@' in row]
        errors=[row for row in data.splitlines() if '# ERROR' in row]
        results.append(dict(name=name,expected=exp,got=got,error=errors,ok=not errors and got==exp))
(out/'answers.json').write_text(json.dumps(results,indent=2))
bad=[t for t in results if not t['ok']]
print('checks',len(results),'failed',len(bad),'refused',sum(bool(t['error']) for t in bad))
if bad:print(bad[0])
sys.exit(int(bool(bad)))
