import re,sys,subprocess as sp
from pathlib import Path
names=[]
folder=Path(sys.argv[1])
patches=list(folder.glob('*.patch'))
if '--with-69' in sys.argv:patches.extend((folder.parent/'optional').glob('69-*.patch'))
for patch in sorted(patches,key=lambda p:p.name):
    if int(patch.name[:2])>int(sys.argv[3]):continue
    names+=re.findall(r'^\+\s+TEST_CASE\("(\w+)"\)',patch.read_text(),re.M)
names=list(dict.fromkeys(names)); assert len(set(names))==len(names) and len(names)>=18
print(*names,sep='\n',flush=True)
run=sp.run(['blink','-jm',sys.argv[2],'--no-colors','--test-case='+','.join(names)],stdout=sp.PIPE,stderr=sp.STDOUT,text=True)
print(run.stdout)
run.check_returncode()
assert ('test cases: '+str(len(names))+' |') in ' '.join(run.stdout.split()) and 'SUCCESS!' in run.stdout
