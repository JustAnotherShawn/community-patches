"""Predict first-sample arc availability before reading the locked-body measurements."""
import math, csv, sys
from pathlib import Path
u=9.74253273
q=.997607768
w=-.0691284537
core=(.498099595-.05)*(abs(1-2*q*q)+abs(2*q*w))
span=math.sqrt((.10+.02)**2-(.10-.005)**2)
end=.05-core
start=end-span
for n in (1,2,4,16):
    travel=u/(60*n)
    skip=[]
    for i in range(64):
        x=-3.22179365+u*(i-32)/(64*60)
        sampled=x+travel*math.ceil((start-x)/travel)
        if sampled>=end: skip.append(i)
    print(60*n, 'Hz, skipped',len(skip),'of 64',skip)
    if len(sys.argv)>1 and n<=2:
        with (Path(sys.argv[1])/f'after-locked-5.0-default-{n}.tsv').open() as f:
            misses=[i for i,row in enumerate(csv.DictReader(f,delimiter='\t')) if float(row['peak_mm'])==0]
        if skip!=misses: raise RuntimeError((skip,misses))
        print('Prediction matches the measured no-lift phases')
