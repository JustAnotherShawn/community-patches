from pathlib import Path
import statistics as s, csv, sys
dirs=[Path(p) for p in sys.argv[1:]] or [Path('.')]
for w in [4,8]:
 sets=[]
 for folder in dirs:
  with open(folder/f'fa-{w}.csv') as fp:
   d={(int(r['active']),int(r['trial']),int(r['pad'])):float(r['us']) for r in csv.DictReader(fp)}
   assert len(d)==216
   sets.append(d)
 for k in [256,512,4096,8192]:
  xs=[100*(d[k,i,64]/d[k,i,128]-1) for d in sets for i in range(18)]
  print(w,k,'percent quartiles',*[round(x,2) for x in s.quantiles(xs)],'wins',sum(x>0 for x in xs),'/',len(xs))
