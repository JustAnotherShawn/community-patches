"""Recheck a local build with fresh results. No network access needed."""
import argparse
from pathlib import Path
import subprocess
import sys
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('bin',type=Path,help='directory with qc, qcx, typed and mixed')
p.add_argument('output',type=Path,help='new directory for this run')
args=p.parse_args()
src=Path(__file__).resolve().parent
out=args.output.resolve()
bin_dir=args.bin.resolve(strict=True)
out.mkdir(exist_ok=False)
for name,command in [
        ('typed',[bin_dir/'typed']),
        ('mixed',[bin_dir/'mixed']),
        ('long-calendar',[sys.executable,'-B',src/'long-calendar.py',bin_dir/'qcx','extremes']),
        ('gap',[sys.executable,'-B',src/'gap.py',bin_dir/'qcx','gap']),
        ('zone-stream',[sys.executable,'-B',src/'zone-stream.py',bin_dir/'qcx','zones']),
        ('elapsed',[sys.executable,'-B',src/'elapsed.py',bin_dir/'qc','elapsed']),
        ('duration-stream',[sys.executable,'-B',src/'duration-stream.py',bin_dir/'qcx','duration']),
        ('mixed-wide',[sys.executable,'-B',src/'mixed-wide.py',bin_dir/'qcx','wide'])]:
    result=subprocess.run(command,cwd=out,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,timeout=400)
    (out/(name+'.log')).write_text(result.stdout)
    print(name,result.returncode,result.stdout.splitlines()[-1:] or [''],flush=True)
    result.check_returncode()
