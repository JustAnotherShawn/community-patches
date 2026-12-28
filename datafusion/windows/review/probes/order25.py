"""Check interval ordering after both bounds and the key type are known."""
from pathlib import Path
import sys,subprocess,json,hashlib
exe=Path(sys.argv[1]).resolve(strict=True)
out=Path(sys.argv[2])
out.mkdir()
cases=[]
def add(t,a,b,valid):
    for following in (False,True):
        frame=(f"'{b}' FOLLOWING AND INTERVAL '{a}' FOLLOWING" if following else f"'{a}' PRECEDING AND INTERVAL '{b}' PRECEDING")
        q=f"""SELECT count(*) OVER (ORDER BY k RANGE BETWEEN INTERVAL {frame}) FROM (SELECT arrow_cast(i,'{t}') k FROM (VALUES (0)) v(i))"""
        cases.append((q,valid))
for zone in ('None','Some("UTC")','Some("+10:00")','Some("Europe/Berlin")','Some("Australia/Melbourne")','Some("Pacific/Apia")','Some("Pacific/Pago_Pago")'):
    t=f"Timestamp(Second, {zone})"
    fixed=zone in ('None','Some("UTC")','Some("+10:00")')
    for a,b,valid in [('1 day','48 hours','Pacific/' in zone),('23 hours','1 day',not fixed),
                      ('1 day','24 hours',True),('1 month','40 days',False),
                      ('30 days','1 month',True),('1 month','30 days',True),
                      ('1 day -20 hours','12 hours',False if fixed else None),
                      ('2 days','1 day',True)]:
        if valid is not None:add(t,a,b,valid)
for t in ('Date32','Date64'):
    for a,b,valid in [('1 day','48 hours',False),('1 month','40 days',False),('1 month','30 days',True),('1 day','24 hours',True)]:
        add(t,a,b,valid)
sql=out/'order.sql'
sql.write_text('\n;;\n'.join(q for q,v in cases)+'\n')
p=subprocess.run([exe,sql,'1','1'],text=True,capture_output=True,timeout=120)
(out/'order.log').write_text(p.stdout+p.stderr)
p.check_returncode()
blocks=p.stdout.split('==\n')
assert len(blocks)==len(cases)+1 and not blocks[-1].strip() and 'panicked' not in p.stderr
bad=[]
for (q,valid),block in zip(cases,blocks[:-1],strict=True):
    got=[line.split('\t')[0] for line in block.splitlines() if '\t@' in line]
    # The sole row is at 1970 UTC. Neither positive offset can include it.
    ok=(got==['0'] and '# ERROR' not in block) if valid else (not got and 'Invalid window frame: start bound' in block)
    if not ok:bad.append([q,valid,block])
print('cases',len(cases),'rejected by design',sum(not v for _,v in cases),'unexpected',len(bad))
(out/'summary.json').write_text(json.dumps(dict(exe_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(),total=len(cases),reversed=sum(not v for _,v in cases),unexpected=bad),indent=2))
sys.exit(bool(bad))
