"""Check the effect of physics frequency without using --fixed-fps."""
from pathlib import Path
import csv, os, sys, shutil, subprocess, tempfile, re
base=Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as temp, open(sys.argv[3],'w') as f:
    scene=Path(temp)/'scene'
    home=Path(temp)/'home'
    home.mkdir()
    shutil.copytree(base/'test',scene,ignore=shutil.ignore_patterns('.godot'))
    (scene/'.godot').mkdir()
    (scene/'.godot/global_script_class_cache.cfg').write_text('list=[]\n')
    writer=csv.writer(f)
    writer.writerow('build,physics_hz,workers,occupied,ms,frames,ticks,warn,worst_tick,worst_us'.split(','))
    for hz,delay,frames in [(60,350,85),(60,2050,276),(120,1100,158),(240,600,100),(480,350,85)]:
        (scene/'project.godot').write_text((base/'test/project.godot').read_text().replace('second=480','second='+str(hz)))
        for binary,name in zip(sys.argv[1:3],['stock','patched']):
            rc=subprocess.run([str(Path(binary).resolve()),'--headless','--path',str(scene),'--max-fps','120','--quit-after',str(frames),'--','2',str(delay),'1','-'],capture_output=True,text=True,timeout=10,check=True,env=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home)))
            log=rc.stdout+rc.stderr
            assert 'ERROR:' not in log and ('ticks='+str(hz)+' workers=2') in log,log
            n,ix,us=re.search(r'RESULT ticks=(\d+) worst_tick=(\d+) worst_us=(\d+)',log).groups()
            row=[name,hz,2,2,delay,frames,n,int('Jolt Physics job system exceeded' in log),ix,us]
            print(row,flush=True)
            writer.writerow(row)
            f.flush()
