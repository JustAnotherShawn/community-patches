import csv,sys
from pathlib import Path
folder=Path(sys.argv[1])
def get(n,seed):
 p=folder/('tiles-'+n+('' if seed==1 and n!='final' else '-'+str(seed))+'.raw')
 out={int(r.split()[1]):list(map(float,r.split()[2:])) for r in p.read_text().splitlines() if r.startswith('tile ')}
 assert len(out)==1000
 return out
print('before after seed id shape radius width half_turn_mm_before half_turn_mm_after dv_before dv_after tilt_before tilt_after'.replace('half_turn','signed_max').replace(' ','\t'))
for a,b in [('s64','s66'),('s66','final')]:
 for seed in (1,709,912):
  p,q=get(a,seed),get(b,seed)
  assert p.keys()==q.keys()
  groups=[]
  for k in sorted(p):
   u,v=p[k],q[k]
   assert u[:3]==v[:3]
   if u!=v: print(a,b,seed,k,int(u[0]),u[1],u[2],round(u[5]*1000,6),round(v[5]*1000,6),u[6],v[6],u[7],v[7],sep='\t')
  for test in [lambda x:x[5]>.005,lambda x:x[5]<-.025,lambda x:x[6]>.03,lambda x:x[7]>.01,lambda x:x[3]>=0]:
   i,j=({k for k,v in d.items() if test(v)} for d in (p,q))
   groups.append((len(i),len(j),sorted(j-i),sorted(i-j)))
  print(a,b,seed,groups,file=sys.stderr)
