"""Measure the same point residual per grid pose. Each input must be a trusted local Release build."""
from array import array
from pathlib import Path
import csv, json, math, shlex, struct, subprocess as sp, sys, tempfile

here = Path(__file__).resolve().parent
if len(sys.argv) != 3 or not __debug__:
    raise SystemExit('Use python3 pair.py STOCK_BUILD REPAIRED_BUILD with assertions enabled')
def capture(folder, label):
    b = Path(folder).resolve()
    commands = json.loads((b/'compile_commands.json').read_text())
    cmd = shlex.split(next(c['command'] for c in commands if c['file'].endswith('/CollideShapeTests.cpp')))
    flags = cmd[:cmd.index('-o' if '-Winvalid-pch' not in cmd else '-Winvalid-pch')]
    with tempfile.TemporaryDirectory() as work:
        exe = Path(work)/'grid'
        sp.run([*flags, '-DGRID_COMPARE', here/'grid.cpp', b/'libJolt.a', '-framework', 'CoreFoundation', '-o', exe], cwd=b, check=True)
        result = sp.run([exe], cwd=work, check=True, capture_output=True)
        summary = result.stdout.decode().splitlines()
        reference = (here/'results'/label/'grid.txt').read_text().splitlines()
        assert summary == reference, f'{label} summary differs from recorded Release results'
        errors = array('f')
        errors.frombytes(result.stderr)
        assert len(errors) == 3949440 and errors.itemsize == 4
        return errors, list(csv.DictReader(summary, delimiter=' '))

def f32(v):
    return struct.unpack('f', struct.pack('f', v))[0]

a, ar = capture(sys.argv[1], 'stock')
b, br = capture(sys.argv[2], 'repaired')
w = csv.writer(sys.stdout, delimiter='\t', lineterminator='\n')
w.writerow('extent_m poses stock_false_zero stock_flagged repaired_flagged both_flagged stock_zero_now_flagged stock_pass_now_flagged stock_flag_now_pass both_flagged_better both_flagged_equal both_flagged_worse max_stock_error_m max_repaired_error_m'.split())
start=0
for left,right in zip(ar,br):
    assert left['extent']==right['extent'] and left['n']==right['n']
    n=int(left['n'])
    threshold=max(f32(.0001),f32(f32(2.e-6)*float(left['extent'])))
    A=a[start:start+n]
    B=b[start:start+n]
    assert min(B)>=0 and min(A)>=-1 and all(map(math.isfinite,A)) and all(map(math.isfinite,B))
    old=sum(x>threshold for x in A)
    residual=[(x,y) for x,y in zip(A,B) if y>threshold]
    shared=[(x,y) for x,y in residual if x>threshold]
    skipped=sum(x==-1 for x,y in residual)
    introduced=sum(0<=x<=threshold for x,y in residual)
    assert len(residual)==len(shared)+skipped+introduced
    assert A.count(-1)==int(left['zero']) and old==int(left['witness']) and len(residual)==int(right['witness'])
    w.writerow([left['extent'],n,A.count(-1),old,len(residual),len(shared),skipped,introduced,old-len(shared),
                sum(x>y for x,y in shared),sum(x==y for x,y in shared),sum(x<y for x,y in shared),max(A),max(B)])
    start+=n
assert start==len(a)
