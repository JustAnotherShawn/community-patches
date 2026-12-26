"""Secondary workload with no worker holds. Time continuous simulation of 256 cubes."""
import csv,os,sys,shutil,subprocess,tempfile,re,statistics
from pathlib import Path
base=Path(__file__).resolve().parent
with tempfile.TemporaryDirectory() as temp, open(sys.argv[3],'w') as f:
    scene=Path(temp)/'scene'; home=Path(temp)/'home';home.mkdir()
    shutil.copytree(base/'test',scene,ignore=shutil.ignore_patterns('.godot'))
    (scene/'.godot').mkdir()
    (scene/'.godot/global_script_class_cache.cfg').write_text('list=[]\n')
    (scene/'project.godot').write_text((base/'test/project.godot').read_text().replace('max_threads=2','max_threads=4').replace('second=480','second=120'))
    (scene/'bodies.tscn').write_text((base/'test/bodies.tscn').read_text().replace('position = Vector3(0.0, 3, 0.0)','can_sleep = false\nposition = Vector3(-3.5, 0.6, -3.5)'))
    gd=scene/'probe.gd'
    lines=gd.read_text().splitlines()
    for i,line in enumerate(lines):
        if 'body.position = Vector3' in line: lines[i]='        body.position = Vector3(float(i % 8) - 3.5, 0.6 + floori(i/64.0) * 1.07, float(floori(i / 8.0) % 8) - 3.5)'
    gd.write_text(('\n'.join(lines)+'\n').replace('var previous: int','var previous: int\nvar start: int').replace('    var gap := now - previous','    if count == 100:\n        start = now\n    if count == 600:\n        print("INTERVAL ",now-start)\n    var gap := now - previous'))
    writer=csv.writer(f)
    writer.writerow('build,rep,measured_steps,elapsed_us,warn,final_y'.split(','))
    samples={'stock':[],'patched':[]}
    for i in range(8):
        for binary,name in list(zip(sys.argv[1:3],['stock','patched']))[::1 if i%2==0 else -1]:
            rc=subprocess.run([str(Path(binary).resolve()),'--headless','--path',str(scene),'--fixed-fps','60','--quit-after','310','--','0','0','256','-'],capture_output=True,text=True,timeout=20,check=True,env=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home)))
            log=rc.stdout+rc.stderr
            assert 'ERROR:' not in log and 'ticks=120 workers=4' in log,log[:500]
            dt=int(re.search(r'INTERVAL (\d+)',log).group(1))
            y=re.search(r'final_y=([-.\d]+)',log).group(1)
            writer.writerow([name,i+1,500,dt,int('Jolt Physics job system exceeded' in log),y]);f.flush()
            samples[name].append(dt)
    for k,v in samples.items():print(k,v,statistics.median(v))
