"""Replay a single row of a screen.py run. Supply the compiled stairs executable, test, seed, layout and case."""
import os
from pathlib import Path
import subprocess
import sys
from cases import tests, layouts
exe, name, seed, index, case = sys.argv[1:]
index, case, seed = int(index), int(case), int(seed)
assert 0 <= index < len(layouts) and 0 <= case < 240
env = dict(PATH=os.environ['PATH'], TRACE=str(case), HEIGHTS=layouts[index])
env.update({k:str(v) for k,v in tests[name].items()})
subprocess.run([Path(exe).resolve(),str(case+1),str(seed+131*index)], env=env, check=True)
