from pathlib import Path
import re,sys
def load(path):
 out={};i=0; n=0
 for l in Path(path).read_text().splitlines():
  if l.startswith('  '): out[i,int(l.split()[0])]=l.strip()
  elif l.startswith('layout '):
   assert int(l.split(':')[0].split()[1])==i
   i+=1;n+=int(l.split('judged ')[1].split()[0])
  else: raise ValueError(l)
 assert i==10
 return out,n
def compare(f,g):
 a,n=load(f); b,k=load(g); assert n==k
 new=b.keys()-a.keys()
 print(g,n,len(a),len(b),len(a.keys()-b.keys()),len(new),sum('did not arrive' in b[i] for i in new),sum('cr 0 ' in b[i] for i in new),max([float(b[i].split('peak ')[1].split()[0]) for i in new] or [0]),sep='\t')
 if len(new)<10:
  for i in sorted(new):print(i,b[i],file=sys.stderr)
if __name__=='__main__':
 for g in sys.argv[2:]:compare(sys.argv[1],g)
