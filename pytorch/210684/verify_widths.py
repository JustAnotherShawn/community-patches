"""Summarise width_words.py output. Only the Python standard library is needed."""
from collections import Counter
import json
from pathlib import Path
import sys
from width_words import cases, predicted, ROWS


def require(condition, message):
    if not condition:
        raise ValueError(message)


def summarise(path):
    header,*rows = [json.loads(x) for x in Path(path).read_text().splitlines() if x.strip()]
    require(header['shapes'] in [5,34], 'unknown width set')
    full=header['shapes']==34
    require(len(rows)==len(cases(full)), 'incomplete run')
    by_status=Counter()
    families=Counter()
    seen,unverified,changed,bad,hits=0,0,0,0,0
    print("QK V mask kernel writeback | all-ones, column tags, optional original ramp")
    for r,key in zip(rows,cases(full)):
        q,d,masked=key
        require((r["qk"],r["dv"],r["causal"])==key, "shape mismatch")
        require("error" not in r, f"failed compile/run: {key}")
        require(r["predicted"]==predicted(d),"unexpected prediction")
        kernels=r['kernels']
        if len(kernels)==1:
            k=kernels[0]
            family,write=k['family'],k['write']
            con=k['constants']
            require(con['D_V']==d and con['D_QK']==q,'shape mismatch in shader')
            require(len(k['sha256'])==64,'no kernel hash')
            if con.get('BLOCK_M')!=32 or con.get('BLOCK_N')!=32:
                print('  note: different tile', key, con)
        else:
            family,write='unverified','?'
            unverified+=1
        families[family,write]+=1
        line=[]
        for kind in ['ones','tags']+(['constant80'] if key==(80,80,True) else []):
            control=r[kind]
            cols={int(c):v for c,v in control['columns'].items()}
            require(all(0<=c<d and 0<=h<=n<=ROWS and n>0 for c,(n,h) in cols.items()),'invalid column details')
            count=sum(t[0] for t in cols.values())
            half=sum(t[1] for t in cols.values())
            require((control['elements'],control['bad'],control['half_hits'])==(ROWS*d,count,half),'counts disagree')
            label='clean' if count==0 else ('exact_band' if cols=={c:[128,128] for c in predicted(d)} else 'other')
            require(label==control['status'],'classification mismatch')
            require(len(control['row0'])==2, 'bad head count')
            if label in ('clean','exact_band'):
                require(control['row0']==[sorted(cols)]*2,'row 0 mismatch')
            by_status[label]+=1
            seen+=ROWS*d
            bad+=count
            hits+=half
            changed+=control['repeat_changes']
            if label=='clean':line.append('clean')
            else:line.append(f"{label} {sorted(cols)} offsets={[c-d for c in sorted(cols)]} FP16={half}/{count}")
        print(q,d,'causal' if masked else 'plain',family,write,' | '.join(line))
    print(f"shapes={len(rows)}, controls={sum(by_status.values())}, first-pass words={seen}, wrong={bad}, fp16_hits={hits}, changed_on_repeat={changed}")
    print('controls',dict(by_status),'kernels',dict(families))
    if unverified: print('Kernel observation was missing or ambiguous for',unverified,'shapes.')
    return rows


if __name__=="__main__":
    summarise(sys.argv[1])
