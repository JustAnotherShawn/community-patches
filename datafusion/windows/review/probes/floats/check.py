"""Run with 'python3.12 -B check.py SCRATCH', or check saved logs with '--logs DIR'."""
from pathlib import Path
import sys, os, subprocess, shutil, collections

def require(condition, message):
    if not condition:
        raise ValueError(message)

def validate(path):
    text = lambda name: (path / (name+'.log')).read_text().splitlines()
    noise = text('noise')
    require(sum(t.startswith('ok   ') for t in noise) == 4 and not any(
        'WRONG' in t for t in noise), 'The four calculated offsets did not all match')
    for name, end in [('boundary','total=144 bad=0'),('pairs','total=32 failed=0'),
                      ('precision','right=96 refused=0 wrong=0')]:
        lines = text(name)
        require(end in lines and not any(t.startswith('BAD ') for t in lines),name)
    edge = text('float_edge')
    require(len(edge)==1872, 'Missing edge cases')
    counts = collections.Counter()
    for line in edge:
        key, value, mode, got = line.split('\t')
        require('PANIC' not in got, line)
        if any(term in value.lower() for term in ('none','nan','inf','null')):
            counts['special'] += 1
            continue
        x = float(value.split('(')[1][:-1])
        if got.startswith('error'):
            counts['refused'] += 1
            continue
        require(mode in ('p,p','p,cur','cur,f','p,f'), line)
        # All four keys are zero. A single shifted point contains them only at zero.
        want = 4 * int(x == 0 if mode == 'p,p' else x >= 0)
        require(got == f'rows {want}', line)
        counts['checked'] += 1
    require(counts==dict(checked=1224, refused=324, special=324), counts)
    outcomes = {}
    for row in text('raw'):
        t, i, result = row.split(' ',2)
        require((t,i) not in outcomes and 'WRONG' not in result and 'PANIC' not in result, row)
        outcomes[t,i] = result
    require(len(outcomes)==9000, 'Expected 9,000 typed trials')
    print('Calculated 4, exact boundaries 144, pairs 32, precision 96')
    print('Equal-key controls',dict(counts))
    print('Typed trials',dict(collections.Counter(x.split(':')[0] for x in outcomes.values())))

def run(scratch):
    source = Path(__file__).resolve().parent
    scratch = scratch.resolve()
    require((scratch/'upstream/datafusion/core/Cargo.toml').is_file(), 'Need scratch/upstream')
    work = scratch/'float-runner'
    out = scratch/'float-logs'
    out.mkdir()
    shutil.copytree(source.parent/'runner',work)
    (work/'tests').mkdir(exist_ok=True)
    for f, target in [('boundary.rs','src/bin/boundary.rs'), ('gap-pair.rs','src/bin/pairs.rs'),
                      ('float_edge.rs','src/bin/float_edge.rs'), ('float-noise.rs','tests/noise.rs'),
                      ('typed_frames.rs','tests/typed_frames.rs')]:
        shutil.copyfile(source/f,work/target)
    cargo = ['cargo']
    args = ['--offline','--locked','--target-dir',str(scratch/'target')]
    env = dict(os.environ, CARGO_NET_OFFLINE='true')
    def invoke(name, command):
        with (out/(name+'.log')).open('x') as log:
            subprocess.run(command,cwd=work,env=env,check=True,stdout=log)
    subprocess.run(cargo+['build',*args,'--bins'],cwd=work,env=env,check=True)
    for program, name in [('boundary','boundary'), ('pairs','pairs'), ('float_limits','precision'),
                          ('float_edge','float_edge')]:
        invoke(name,[scratch/'target/debug'/program])
    for name in ['DURATIONS','FOCUS','ONLY','LOG']:
        env.pop(name,None)
    invoke('noise',cargo+['test',*args,'--test','noise','--','--nocapture'])
    env.update(N='9000',SEED='28123098',FLOATS='1',THREADS='3',LOG=str(out/'raw.log'))
    invoke('typed_frames',cargo+['test',*args,'--test','typed_frames','--','--nocapture'])
    validate(out)

if __name__ == '__main__':
    if sys.argv[1]=='--logs':
        validate(Path(sys.argv[2]))
    else:
        run(Path(sys.argv[1]))
