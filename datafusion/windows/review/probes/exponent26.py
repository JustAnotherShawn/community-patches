"""Compare exact decimal spellings whose nonzero values are all strictly below one tick."""
from itertools import product
from pathlib import Path
import hashlib,json,subprocess,sys
exe=Path(sys.argv[1]).resolve(strict=True)
out=Path(sys.argv[2])
out.mkdir()
values=['1e-9223372036854775809','1e-9223372036854775808','0.1e-9223372036854775807',
        '9e-99999999999999999999999','1e-4000','1e-400','10e-9223372036854775810',
        '9e-9223372036854775810','10e-1'+'0'*84,'1e-'+'9'*84]
# Order by normalized exponent and exact significand. The final pair is
# equal although the exponent crosses a power of ten.
def rank(x):
    m,e=x.split('e')
    power=int(e)
    a,b=(m+'.').split('.')[:2]
    coef=int(a+b)
    if coef==9:return power-len(b),9
    assert coef in (1,10)
    return power-len(b)+int(coef==10),1
assert rank(values[-1])==rank(values[-2])
cases=[]
for sign,side,(a,b) in product([1,-1],['PRECEDING','FOLLOWING'],product(values,repeat=2)):
    valid=rank(a)>=rank(b) if sign==1 else rank(a)<=rank(b)
    if side=='FOLLOWING':a,b=b,a
    if sign<0:a,b='-'+a,'-'+b
    q=f"""SELECT i,count(*) OVER (ORDER BY k RANGE BETWEEN '{a}' {side} AND '{b}' {side}) n FROM (SELECT column1 i, arrow_cast(column2,'Decimal128(6,0)') k FROM (VALUES (1,1),(2,NULL),(3,2),(4,NULL)) t) ORDER BY i"""
    cases.append((q,valid))
sql=out/'limits.sql'
sql.write_text('\n;;\n'.join(q for q,v in cases)+'\n')
p=subprocess.run([exe,sql,'1','1'],text=True,capture_output=True,timeout=120)
(out/'limits.log').write_text(p.stdout+p.stderr)
p.check_returncode()
blocks=p.stdout.split('==\n')
assert len(blocks)==len(cases)+1 and not blocks[-1].strip() and 'panic' not in p.stderr.lower()
bad=[]
accepted=0
for (q,valid),block in zip(cases,blocks[:-1],strict=True):
    got=[line.split('\t@')[0] for line in block.splitlines() if '\t@' in line]
    # With the small patch 26 (no num-bigint) a reversed frame can also be accepted.
    # It must then give the right rows: no key lies between the offsets.
    empty=got==['1\t0','2\t2','3\t0','4\t2'] and '# ERROR' not in block
    ok=empty or (not valid and not got and 'Invalid window frame: start bound' in block)
    accepted+=empty and not valid
    if not ok:bad.append([q,valid,block])
print('reversed, accepted with right rows',accepted)
print('cases',len(cases),'ordered',sum(v for _,v in cases),'false refusals or wrong rows',sum(v for _,v,_ in bad),'invalid accepted or wrong error',sum(not v for _,v,_ in bad))
(out/'summary.json').write_text(json.dumps(dict(exe_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(),total=len(cases),reversed=sum(not v for _,v in cases),unexpected=bad),indent=2))
sys.exit(bool(bad))
