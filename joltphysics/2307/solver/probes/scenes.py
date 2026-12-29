import csv,subprocess,sys
from pathlib import Path
root=Path.cwd()
name=sys.argv[1]; path=Path(sys.argv[2]); tree=Path(sys.argv[3]).resolve()
path.mkdir(exist_ok=False)
with (path/'hashes.tsv').open('w') as results:
 w=csv.writer(results,delimiter='\t',lineterminator='\n')
 w.writerow(['mode','scene','workers1','workers_max','first','max','agree'])
 for mode in ('single','double'):
  b=root/(name+'-'+mode)
  for scene in ('HighSpeed','ConvexVsMesh','CharacterVirtual','Pyramid','Ragdoll','ConvexHullPile'):
   motion = 'Discrete' if scene=='CharacterVirtual' else 'LinearCast'
   hashes=[]; workers=[]
   for t in ('1','max'):
    run=subprocess.run([b/'PerformanceTest','-q='+motion,'-s='+scene,'-t='+t],cwd=tree,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=210)
    (path/f'{mode}-{scene}-{t}.txt').write_text(run.stdout)
    run.check_returncode()
    quality,n,speed,h=run.stdout.strip().splitlines()[-1].split(', ')
    assert quality==motion and h.startswith('0x')
    hashes.append(h); workers.append(n)
   match=hashes[0]==hashes[1]
   w.writerow([mode,scene,*workers,*hashes,match]); results.flush()
   print(mode,scene,workers,hashes[0],match,flush=True)
