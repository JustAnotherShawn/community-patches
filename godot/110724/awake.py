"""Keep the same cube awake as a 60 Hz control. Stock, proposed and traces."""
from pathlib import Path
import csv, os, sys, shutil, subprocess, tempfile, re
base=Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as temp, open(sys.argv[5],'w') as f:
    scene=Path(temp)/'scene'
    home=Path(temp)/'home'
    home.mkdir()
    shutil.copytree(base/'test',scene,ignore=shutil.ignore_patterns('.godot'))
    (scene/'.godot').mkdir()
    (scene/'.godot/global_script_class_cache.cfg').write_text('list=[]\n')
    writer=csv.writer(f)
    writer.writerow('build,sleep_allowed,ticks,warn,worst_tick,worst_us,created_at_step_120,worker_calls_at_step_120,full_step'.split(','))
    (scene/'project.godot').write_text((base/'test/project.godot').read_text().replace('second=480','second=60'))
    for sleep in ('true','false'):
        (scene/'bodies.tscn').write_text((base/'test/bodies.tscn').read_text().replace('position = Vector3(0.0, 3, 0.0)','can_sleep = '+sleep+'\nposition = Vector3(0.0, 3, 0.0)'))
        for binary,name in zip(sys.argv[1:5],['stock','patched','trace-stock','trace-patched']):
            rc=subprocess.run([str(Path(binary).resolve()),'--headless','--path',str(scene),'--max-fps','120','--quit-after','288','--','2','2200','1','-'],capture_output=True,text=True,timeout=12,check=True,env=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home)))
            log=rc.stdout+rc.stderr
            assert 'ERROR:' not in log and 'ticks=60 workers=2' in log,log[:500]
            n,ix,us=re.search(r'RESULT ticks=(\d+) worst_tick=(\d+) worst_us=(\d+)',log).groups()
            records=[line.split(',') for line in log.splitlines() if line.startswith('SLOTS,')]
            step120=next((r for r in records if r[1:3]==['120','after']),None)
            full=next((r[1] for r in records if r[2]=='full'),'')
            row=[name,sleep,n,int('Jolt Physics job system exceeded' in log),ix,us,step120[3] if step120 else '',step120[8] if step120 else '',full]
            print(row,flush=True)
            writer.writerow(row)
            f.flush()
