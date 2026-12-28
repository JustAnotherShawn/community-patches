"""Run after workload.py with the same output directory. Check its other six columns.
Usage: python3.12 -B check-six.py OUTPUT_DIRECTORY > six.json
"""
from pathlib import Path
import hashlib, json, math, struct, sys

out = Path(sys.argv[1])
meta = json.loads((out / 'workload.json').read_text())
names = ('stddev_pop', 'corr', 'covar_pop', 'regr_slope', 'regr_intercept', 'regr_r2')
scale = 2 ** 40

def scaled(word):
    num, den = struct.unpack('>d', bytes.fromhex(word))[0].as_integer_ratio()
    assert scale % den == 0
    return num * (scale // den)

def root(num, den):
    """Round sqrt(num / den) to the nearest normal binary64, ties to even."""
    assert num >= 0 and den > 0
    if not num:
        return 0.0
    exp = num.bit_length() - den.bit_length()
    if (num << max(0, -exp)) < (den << max(0, exp)):
        exp -= 1
    shift = 52 - exp // 2
    assert -1022 <= exp // 2 <= 1023
    a, b = num << max(0, 2*shift), den << max(0, -2*shift)
    m = math.isqrt(a // b)
    assert 2**52 <= m < 2**53
    midpoint = 4*a - b*(2*m + 1)**2
    m += midpoint > 0 or (midpoint == 0 and (m & 1))
    return math.ldexp(m, -shift)

# Validate the midpoint branches, negative exponents and significand carry.
for base in (2**52, 2**52+1, 2**53-1):
    for power in (-120, -53, 0, 27):
        assert root((2*base+1)**2 << max(0, 2*power), 4 << max(0, -2*power)) == math.ldexp(base+(base&1), power)

def references(values, w):
    sx = sy = xx = xy = yy = 0
    for i, (x,y) in enumerate(values):
        sx += x
        sy += y
        xx += x*x
        xy += x*y
        yy += y*y
        if i >= w:
            a,b = values[i-w]
            sx -= a
            sy -= b
            xx -= a*a
            xy -= a*b
            yy -= b*b
        n = min(i+1,w)
        u, v, p = n*xx-sx*sx, n*yy-sy*sy, n*xy-sx*sy
        assert 0 <= p*p <= u*v
        if n == 1:
            yield (0.,None,0.,None,None,None)
            continue
        assert u > 0 and v > 0
        corr = root(p*p,u*v)
        yield (root(u,(n*scale)**2), -corr if p < 0 else corr, p/(n*scale)**2,
               p/u, (sy*u-sx*p)/(n*scale*u), p*p/(u*v))

def bits(x):
    mag = int.from_bytes(struct.pack('>d',abs(x)), 'big')
    return -mag if x < 0 else mag

def read_checked(path, digest):
    assert hashlib.sha256(path.read_bytes()).hexdigest() == digest
    return path.open()

values = []
with read_checked(out/'series.tsv',meta['source_sha256']) as inp:
    for line in inp:
        _, i, x, y, _, _ = line.split()
        assert int(i) == len(values)
        values.append((scaled(x),scaled(y)))
assert len(values) == meta['rows'] == 100000
report = {}
for w in (512,8192):
    q = 'nine_' + str(w)
    refs = list(references(values,w))
    report[q] = {}
    for tag in ('stock','candidate'):
        stats = {label:dict(exact=0, null_ok=0, invalid=0, over_1_step=0,
                            over_1ppm_after_expiry=0, max_steps=0) for label in names}
        with read_checked(out/f'{q}-{tag}.tsv', meta['answers'][q][tag]['sha256']) as inp:
            assert next(inp).startswith('# t')
            for i,(line,row) in enumerate(zip(inp,refs,strict=True)):
                t,*fields = line.split()
                assert int(t)==i and len(fields)==9
                for label,s,want in zip(names,fields[3:],row,strict=True):
                    c = stats[label]
                    got = None if s=='null' else float(s)
                    if got is None and want is None:
                        c['null_ok'] += 1
                        continue
                    if want is None or got is None or not math.isfinite(got):
                        c['invalid'] += 1
                        c['over_1ppm_after_expiry'] += i>=w
                        continue
                    dist = abs(bits(got)-bits(want))
                    c['exact'] += dist==0
                    c['over_1_step'] += dist>1
                    c['over_1ppm_after_expiry'] += i>=w and abs(got-want)>abs(want)*1e-6
                    if dist>c['max_steps']:
                        c.update(max_steps=dist, worst=[i,want,got])
        report[q][tag] = stats
print(json.dumps(report,indent=2,allow_nan=False))
