"""Replay a fixed, rounded contact on an existing Apple Silicon CMake Release build with trusted compiler flags."""
import sys,os,subprocess as sp,shlex,json,tempfile,csv,io,math,statistics as st
from pathlib import Path
if not __debug__: raise RuntimeError('Use Python without -O')
src=Path(__file__).resolve().parent
out=Path(sys.argv[1]).resolve()
out.mkdir(parents=True,exist_ok=False)
env={k:v for k,v in os.environ.items() if k not in ('CCD','CASTP','FREE','NO_CACHE','NO_REDUCE','SPEC','SLOP','TRACE')}
modes={'default':{},'no_cache':{'NO_CACHE':'1'},'no_reduce':{'NO_REDUCE':'1'},'small_slop':{'SLOP':'.000025'},'cast_default':{'CCD':'.75'},'cast_threshold':{'CCD':'.01'},'cast_tight':{'CCD':'.01','CASTP':'.0001'}}
fields=['build','mode','body','Hz','count','no_lift','end_off','min_mm','median_mm','max_mm','phase22_mm','phase32_mm']
with (out/'summary.tsv').open('x') as summary,(out/'phase.tsv').open('x') as dump:
    table=csv.writer(summary,delimiter='\t',lineterminator='\n')
    table.writerow(fields)
    raw=csv.writer(dump,delimiter='\t',lineterminator='\n')
    head=False
    for arg in sys.argv[2:]:
        b=Path(arg).resolve()
        records=json.loads((b/'compile_commands.json').read_text())
        cmd=shlex.split(next(row['command'] for row in records if row['file'].endswith('/CollideShapeTests.cpp')))
        flags=cmd[:cmd.index('-o' if '-Winvalid-pch' not in cmd else '-Winvalid-pch')]
        with tempfile.TemporaryDirectory(dir=out) as tmp:
            exe=Path(tmp)/'phase'
            sp.run([*flags,src/'phase.cpp',b/'libJolt.a','-framework','CoreFoundation','-o',exe],cwd=b,check=True)
            for i in (0,6,22,32):
                (out/f'{b.name}-{i}.log').write_bytes(sp.check_output([exe,'1',str(i)],env=env|{'TRACE':'1'}))
            for body in ('locked','free'):
                for mode,opts in modes.items():
                    for n in ([1,2,4,16] if mode=='default' else [1]):
                        t=sp.check_output([exe,str(n)],env=env|opts|({'FREE':'1'} if body=='free' else {}),text=True)
                        read=csv.DictReader(io.StringIO(t),delimiter='\t')
                        if not head:
                            raw.writerow(['build','mode','body','sample',*read.fieldnames])
                            head=True
                        rows=list(read)
                        assert len(rows)==64
                        for i,row in enumerate(rows):
                            raw.writerow([b.name,mode,body,i,*row.values()])
                            assert all(math.isfinite(float(v)) for v in row.values())
                        peaks=[float(r['peak_mm']) for r in rows]
                        ends=[float(r['final_mm']) for r in rows]
                        table.writerow([b.name,mode,body,n*60,len(rows),sum(p==0 for p in peaks),sum(abs(h-5)>.1 for h in ends),*[f'{x:.6f}' for x in [min(peaks),st.median(peaks),max(peaks),peaks[22],peaks[32]]]])
            summary.flush()
            print(b.name,flush=True)
