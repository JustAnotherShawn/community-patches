"""Compare two encodings of (-2^31 civil days + half a second) at second precision."""
from calendar import timegm
from hashlib import sha256
from pathlib import Path
import json, subprocess, sys

exe = Path(sys.argv[1]).resolve(strict=True)
out = Path(sys.argv[2]).resolve()
out.mkdir(parents=True, exist_ok=False)
src = Path(__file__).resolve().parent / 'minimum-days.sql'
delta = {'A': '-2147483648 days 500 milliseconds', 'B': '-2147483647 days -86399500 milliseconds'}
width = 2**31 * 86400
cases = []
for i, q in enumerate(src.read_text().strip().split('\n;;\n')):
    cases.append((f'original-{i}', q, ['1\t2', '2\t0', '3\t0', '4\t2']))
assert len(cases) == 2

for zone in [None, 'UTC', '+05:30', '-10:00', 'Etc/UTC', 'GMT', 'Etc/GMT-10', 'Europe/Berlin']:
    tz = 'None' if zone is None else f'Some("{zone}")'
    for side in ['PRECEDING', 'FOLLOWING']:
        for order in ['ASC', 'DESC']:
            add = (order == 'ASC') == (side == 'FOLLOWING')
            for far, near in ['BA', 'AB', 'AA', 'BB']:
                # Choose the distant source so the two calendar shifts land on
                # opposite sides of Berlin's 2025 autumn or spring transition.
                # The pinned far-future offset is +3600 s, far-past LMT +3208 s.
                month, day = (3, 29) if far == 'A' else (10, 25)
                noon = timegm((2025, month, day + int(not add), 12, 0, 0))
                x = noon + (width - 3600 if add else -width - 3208)
                # For addition the two UTC targets are noon minus 2 h and
                # noon minus 1 h, both +0.5 s. For subtraction both are -0.5 s.
                left = noon - 7200 - int(not add)
                keys = [None, left, left+1, left+1, left+3600, left+3601, x, None]
                # Only the anchor can select finite keys. A 23/25 h calendar
                # day makes the inclusive targets straddle rows 3,4,5.
                real = zone == 'Europe/Berlin' and far != near
                expected = []
                for i, key in enumerate(keys, 1):
                    count, mask = (2, 129) if key is None else (3, 28) if real and key == x else (0, 'null')
                    expected.append(f'{i}\t{count}\t{mask}')
                rows = ','.join(f"({i},{1<<(i-1)},{k if k is not None else 'NULL'})" for i,k in enumerate(keys,1))
                a,b = (far,near) if side == 'PRECEDING' else (near,far)
                q = f"""SELECT i,count(*) OVER w,sum(m) OVER w FROM
 (SELECT i,m,arrow_cast(u,'Timestamp(Second, {tz})') k FROM (VALUES {rows}) v(i,m,u))
 WINDOW w AS (ORDER BY k {order} NULLS LAST RANGE BETWEEN INTERVAL '{delta[a]}' {side} AND INTERVAL '{delta[b]}' {side})
 ORDER BY i"""
                cases.append((f'{zone} {side} {order} far={far} near={near}', q, expected))

sql = out / 'minimum.sql'
sql.write_text('\n;;\n'.join(q for _,q,_ in cases)+'\n')
r = subprocess.run([exe, sql, '1', '1'], capture_output=True, text=True, timeout=90)
(out/'minimum.out').write_text(r.stdout)
(out/'minimum.err').write_text(r.stderr)
blocks = r.stdout.split('==\n')
result = []
for n,(name,_,expected) in enumerate(cases):
    b = blocks[n] if n < len(blocks)-1 else ''
    actual = [s.split('\t@')[0] for s in b.splitlines() if '\t@' in s]
    err = [s for s in b.splitlines() if s.startswith('# ERROR')]
    result.append(dict(name=name, block=n+1, expected=expected, actual=actual, errors=err, ok=not err and expected==actual))
(out/'results.json').write_text(json.dumps(dict(binary=sha256(exe.read_bytes()).hexdigest(),rc=r.returncode,cases=result),indent=2)+'\n')
for tag in dict.fromkeys(v['name'].split()[0] for v in result):
    group = [v for v in result if v['name'].split()[0]==tag]
    print(tag,'checked',len(group),'refused',sum(bool(v['errors']) for v in group),'wrong',sum(not v['ok'] and not v['errors'] for v in group))
sys.exit(int(bool(r.returncode or 'panick' in r.stderr.lower() or len(blocks)!=len(cases)+1 or not all(v['ok'] for v in result))))
