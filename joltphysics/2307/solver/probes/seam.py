"""Reproduce case 209 with two compiled stairs executables."""
from pathlib import Path
import os
import re
import subprocess
import sys

out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=False)
print('build search_mm step30_vx step30_vy step31_vx step31_vy peak_above_top_mm'.replace(' ','\t'))
for name, filename in zip(('before','after'),sys.argv[2:],strict=True):
    first = None
    for search in (14.9,15.1,20):
        env = dict(PATH=os.environ['PATH'],SUB='3',TRACE='209',HEIGHTS='3.97 2.03 3 0',
                   SPEC=str(search*.001))
        raw = subprocess.check_output([Path(filename).resolve(),'210','363'],text=True,env=env)
        (out/f'{name}-{search}.txt').write_text(raw)
        states = [line.split() for line in raw.splitlines() if re.match(r'^ +step [0-9]+ x ',line)]
        assert len(states)>43
        assert all(int(s[1])==i for i,s in enumerate(states))
        if first is None:
            first=states[:31]
        assert first==states[:31]
        print(name,search,*states[30][-2:],*states[31][-2:],
              round(max(float(s[5]) for s in states)-3.97,5),sep='\t')
