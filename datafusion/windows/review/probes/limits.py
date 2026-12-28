"""Replay offset and time zone counterexamples on the candidate. No downloads."""
from pathlib import Path
import hashlib, json, subprocess, sys
base=Path(__file__).resolve().parent
bin_dir=Path(sys.argv[1]).resolve(strict=True)
out=Path(sys.argv[2]).resolve()
out.mkdir()
qcx=bin_dir/'qcx'
report={}
def run(name, args):
    r=subprocess.run(args,text=True,capture_output=True,cwd=out,timeout=360)
    (out/(name+'.log')).write_text(r.stdout+r.stderr)
    r.check_returncode()
    assert 'panicked' not in r.stderr
    print(name,'ok',flush=True)
    return r.stdout
for app in ['qcx','minimum','mixed_scale','float_limits']:
    report[app]=hashlib.sha256((bin_dir/app).read_bytes()).hexdigest()
minimum=run('minimum',[bin_dir/'minimum']).splitlines()
assert minimum.count('OK')==4 and sum(line.startswith('REJECTED') for line in minimum)==2
assert not any('BAD' in s for s in minimum)
assert 'right=16 total=16' in run('mixed_scale',[bin_dir/'mixed_scale'])
assert 'right=96 refused=0 wrong=0' in run('float_limits',[bin_dir/'float_limits'])
run('minimum_zone',[sys.executable,'-B',base/'minimum_zone.py',qcx,out/'minimum_zone'])
zs=json.loads((out/'minimum_zone/results.json').read_text())
assert zs['binary']==report['qcx'] and len(zs['cases'])==130 and all(row['ok'] for row in zs['cases'])
for case,expected in [
        ('frames-between-two-steps',[[[i,0 if i<=3 else 2,0 if i<=3 else 2] for i in range(1,6)]]+[[[i,0] for i in range(1,4)]]*3+[None]),
        ('melbourne-order',[None,None])]:
    blocks=run(case,[qcx,base/(case+'.sql'),'1','1']).split('==\n')
    assert len(blocks)==len(expected)+1 and not blocks[-1].strip()
    for block,want in zip(blocks[:-1],expected,strict=True):
        rows=[list(map(int,line.split('\t@')[0].split('\t'))) for line in block.splitlines() if '\t@' in line]
        if want is None:
            assert 'Invalid window frame: start bound' in block and not rows
        else:
            assert rows==want and '# ERROR' not in block
for name in ['opposite','zones21','order25','exponent26']:
    run(name,[sys.executable,'-B',base/(name+'.py'),qcx,out/name])
assert json.loads((out/'opposite/failures.json').read_text())==[]
assert len(json.loads((out/'opposite/oracle.json').read_text()))==112
z=json.loads((out/'zones21/results.json').read_text())
assert z['failures']==0 and z['qcx_sha256']==report['qcx']
for group,n,reg in zip(z['runs'],[1208,258,258],[0,124,124],strict=True):
    check=group['records']
    assert len(check)==n and all(x['ok'] for x in check)
    assert sum(x['name'].startswith('register ') for x in check)==reg
for name,n in [('order25',120),('exponent26',400)]:
    j=json.loads((out/name/'summary.json').read_text())
    assert j['total']==n and not j['unexpected'] and j['exe_sha256']==report['qcx']
# Explicitly account for the validation difference. Do not silently equate
# correct empty frames with strict rejection.
assert 'reversed, accepted with right rows 148' in (out/'exponent26.log').read_text()
print('Out-of-range exponents: 148 reversed cases returned empty finite frames and NULL peers.')
(out/'checked.json').write_text(json.dumps(report,indent=2)+'\n')
print('All signed, scale, calendar and row-membership checks passed.')
