"""Local wall time and independent accuracy check on the same 100,000 ordered rows.
Usage: python3.12 -B workload.py STOCK_QC CANDIDATE_QC NEW_OUTPUT_DIRECTORY
Each qc binary must be built in release mode against its corresponding checkout.
"""
from pathlib import Path
import hashlib, json, math, statistics, struct, subprocess, sys
bins=dict(stock=Path(sys.argv[1]).resolve(strict=True),candidate=Path(sys.argv[2]).resolve(strict=True))
out=Path(sys.argv[3]).resolve()
out.mkdir()
N=100_000
widths=(512,8192)
scale=2**23
def sha(f):return hashlib.sha256(f.read_bytes()).hexdigest()
def bits(x):return struct.pack('>d',x).hex()
xs=[]
source=out/'series.tsv'
with source.open('x') as f:
    for i in range(N):
        x=1e20 if i==0 else (100_000_000_000+((i*7919)%20001)-10000)/100
        y=(500_000+((i*4231)%11001)-5500)/100
        numer,denom=x.as_integer_ratio()
        assert scale%denom==0
        xs.append(numer*(scale//denom))
        print(0,i,bits(x),bits(y),1,i,sep='\t',file=f)
measures=['sum(x)','avg(x)','var_pop(x)','stddev_pop(x)','corr(y,x)','covar_pop(y,x)','regr_slope(y,x)','regr_intercept(y,x)','regr_r2(y,x)']
sql={}
for width in widths:
    for label,fields in [('variance',[2]),('pair',[0,1]),('nine',list(range(9)))]:
        expr=','.join(f'{measures[i]} OVER w AS m{i}' for i in fields)
        sql[f'{label}_{width}']=f'SELECT t,{expr} FROM t WINDOW w AS (ORDER BY t ROWS BETWEEN {width-1} PRECEDING AND CURRENT ROW) ORDER BY t'
test=out/'bench.sql'
test.write_text(''.join(f'-- {key}\n{q};\n' for key,q in sql.items()))
report={'rows':N,'batch':8192,'partitions':1,'source_sha256':sha(source),'sql_sha256':sha(test),
        'qcs':{tag:sha(exe) for tag,exe in bins.items()},'time_ms':{},'answers':{}}
# Before timing, run each query once in that same process. Repeat in the
# opposite order on the second pass. Timing includes SQL and collection.
times={tag:{q:[] for q in sql} for tag in bins}
for roundno,tags in enumerate([list(bins),list(reversed(bins))]):
    for tag in tags:
        result=subprocess.run([bins[tag],'bench',source,test,'3','8192','1'],text=True,capture_output=True,timeout=240)
        (out/f'{roundno}-{tag}.raw').write_text(result.stdout+result.stderr)
        result.check_returncode()
        assert len(result.stdout.splitlines())==len(sql)
        for line in result.stdout.splitlines():
            key,*ns=line.split('\t')
            assert len(ns)==3
            times[tag][key].extend(int(t)*1e-6 for t in ns)
for q in sql:
    row={}
    for tag in bins:
        samples=times[tag][q]
        assert len(samples)==6 and min(samples)>0
        row[tag]=dict(median=round(statistics.median(samples),3),samples=samples)
    row['extra_ms']=round(row['candidate']['median']-row['stock']['median'],3)
    report['time_ms'][q]=row
    print(q,' '.join(f'{k}={row[k]["median"]:.3f}' for k in bins),'extra',row['extra_ms'],flush=True)
# All inputs are exact multiples of 2^-23. Accumulate scaled integers with
# unbounded precision and round just once per answer, at division.
for w in widths:
    expected=[]
    s=ss=0
    for i,x in enumerate(xs):
        s+=x
        ss+=x*x
        if i>=w:
            y=xs[i-w]
            s-=y
            ss-=y*y
        n=min(i+1,w)
        expected.append([s/scale,s/(n*scale),(n*ss-s*s)/((n*scale)**2)])
    for label,fields in [('variance',[2]),('pair',[0,1]),('nine',[0,1,2])]:
        name=f'{label}_{w}'
        file=out/(name+'.sql')
        file.write_text(sql[name]+';\n')
        report['answers'][name]={}
        for tag,exe in bins.items():
            path=out/f'{name}-{tag}.tsv'
            with path.open('x') as f:
                subprocess.run([exe,'run',source,file,'8192','1'],check=True,stdout=f,stderr=subprocess.STDOUT,timeout=180)
            counters={measures[j]:dict(exact=0,over_1ulp=0,over_1ppm_after_expiry=0,nonfinite=0,first_after_expiry=None) for j in fields}
            i=0
            for line in path.open():
                if line.startswith('#'):
                    assert not line.startswith('# ERROR')
                    continue
                raw=line.strip().split('\t')
                assert int(raw[0])==i and len(raw)==1+(9 if label=='nine' else len(fields))
                for j,v in zip(fields,raw[1:]):
                    c=counters[measures[j]]
                    got=float(v)
                    want=expected[i][j]
                    if i==w:c['first_after_expiry']=[want,got if math.isfinite(got) else str(got)]
                    c['nonfinite']+=int(not math.isfinite(got))
                    c['exact']+=int(got==want)
                    c['over_1ulp']+=int(not math.isfinite(got) or abs(got-want)>math.ulp(want))
                    c['over_1ppm_after_expiry']+=int(i>=w and (not math.isfinite(got) or abs(got-want)>1e-6*abs(want)))
                i+=1
            assert i==N
            report['answers'][name][tag]=dict(counts=counters,sha256=sha(path))
            print(name,tag,[(k,c['exact'],c['over_1ulp'],c['over_1ppm_after_expiry']) for k,c in counters.items()],flush=True)
(out/'workload.json').write_text(json.dumps(report,indent=2,allow_nan=False)+'\n')
