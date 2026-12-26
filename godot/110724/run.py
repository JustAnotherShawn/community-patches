"""Run against stock and patched Godot 4.7.2 binaries, no editor needed."""
from pathlib import Path
import argparse, tempfile, shutil, subprocess, os, re, csv, statistics as st, itertools, json
base=Path(__file__).resolve().parent
ap=argparse.ArgumentParser(description=__doc__)
ap.add_argument('stock',type=Path)
ap.add_argument('patched',type=Path)
ap.add_argument('--traces',nargs=2,metavar=('TRACE_STOCK','TRACE_PATCHED'),type=Path)
ap.add_argument('--out',type=Path,default=Path('measurement'))
ap.add_argument('--n',type=int,default=8)
args=ap.parse_args()
dest=args.out.resolve()
dest.mkdir(exist_ok=True,parents=True)
def run(binary,workers,occupied,ms,bodies,mode='fixed',capture=False,trace=False):
    cfg=scene/'project.godot'
    cfg.write_text((base/'test/project.godot').read_text().replace('max_threads=2',f'max_threads={workers}'))
    path=scene.parent/'state.bin'
    if path.exists(): path.unlink()
    command=[str(binary.resolve()),'--headless','--path',str(scene),'--log-file',str(scene.parent/'run.log')]
    if mode=='fixed': command+=['--fixed-fps','60','--quit-after','300']
    else: command+=['--max-fps','120','--quit-after','90']
    command+=['--',str(occupied),str(ms),str(bodies),str(path) if capture else '-']
    rc=subprocess.run(command,capture_output=True,text=True,timeout=20,env=env)
    log=rc.stdout+'\n'+rc.stderr
    assert rc.returncode==0 and 'ERROR:' not in log and 'CONFIG Jolt Physics ticks=480' in log,log[:1500]
    match=re.search(r'RESULT ticks=(\d+) worst_tick=(\d+) worst_us=(\d+) final_y=([-.\d]+)',log)
    assert match,log[:1500]
    ticks,worst,us=map(int,match.groups()[:3])
    if mode=='fixed': assert ticks==2399,log[:1500]
    warn=int('Jolt Physics job system exceeded' in log)
    state=path.read_bytes() if capture else None
    if capture: assert len(state)==ticks*bodies*19*4
    records=[]
    if trace:
        for row in log.splitlines():
            if not row.startswith('SLOTS,'):continue
            _,step,phase,created,freed,live,done,prior,calls,slots,name=row.split(',',10)
            assert len(slots)==2048 and int(created)-int(freed)==int(live)==2048-slots.count('.')
            assert int(done)==slots.count('o')+slots.count('d') and int(prior)==slots.count('o')
            rle=[[k,len(list(g))] for k,g in itertools.groupby(slots)]
            records.append([int(step),phase,*map(int,[created,freed,live,done,prior,calls]),rle,name])
        assert records
    return [ticks,warn,worst,us,float(match.group(4))],state,records

pair=[('stock',args.stock),('patched',args.patched)]
with tempfile.TemporaryDirectory() as temp:
    home=Path(temp)/'home'; home.mkdir()
    env=dict(os.environ,HOME=str(home),CFFIXED_USER_HOME=str(home))
    scene=Path(temp)/'test'
    shutil.copytree(base/'test',scene,ignore=shutil.ignore_patterns('.godot'))
    (scene/'.godot').mkdir()
    (scene/'.godot/global_script_class_cache.cfg').write_text('list=[]\n')
    with (dest/'timings.csv').open('w',newline='') as f:
        writer=csv.writer(f)
        writer.writerow('build,mode,workers,occupied,ms,bodies,run,ticks,warn,worst_tick,worst_us,final_y'.split(','))
        for w,k,ms,b,kind,reps in [(2,2,150,1,'fixed',args.n),(2,0,0,1,'fixed',args.n),(2,1,150,1,'fixed',args.n),(2,2,150,64,'fixed',4),(1,1,150,1,'fixed',4),(4,4,150,1,'fixed',4),(2,2,350,1,'paced',3)]:
            series={'stock':[],'patched':[]}
            for r in range(reps):
                for label,binary in (pair if r%2==0 else pair[::-1]):
                    result,_,_=run(binary,w,k,ms,b,kind)
                    writer.writerow([label,kind,w,k,ms,b,r+1,*result])
                    series[label].append(result)
                f.flush()
            for label,results in series.items():
                print(label,w,k,b,kind,'warn',sum(x[1] for x in results),'of',reps,'median max ms',st.median(x[3] for x in results)/1000,'worst ticks',[x[2] for x in results],flush=True)
    with (dest/'states.csv').open('w',newline='') as f:
        writer=csv.writer(f)
        writer.writerow(['workers','occupied','bodies','ticks','bytes','differing_bytes','first_differing_tick_zero_based'])
        for w,k,b in [(2,0,1),(2,2,1),(2,0,64),(2,2,64),(1,1,1),(4,4,1)]:
            a,bb=[run(binary,w,k,150,b,capture=True)[1] for _,binary in pair]
            n=0 if a==bb else sum(x!=y for x,y in zip(a,bb))
            first='' if a==bb else next(i//(19*4*b) for i,(x,y) in enumerate(zip(a,bb)) if x!=y)
            writer.writerow([w,k,b,2399,len(a),n,first])
            print('state',w,k,b,n,first,flush=True)
    if args.traces:
        for (label,_),binary in zip(pair,args.traces):
            for w,b in [(2,1),(1,1),(4,1),(2,64)]:
                _,_,records=run(binary,w,w,250,b,trace=True)
                file=dest/f'{label}-w{w}-b{b}.json'
                file.write_text(json.dumps(records,separators=(',',':'))+'\n')
                print(file.name, 'step 1 created',records[0][2], 'full',[(r[:8],r[9]) for r in records if r[1]=='full'],flush=True)
