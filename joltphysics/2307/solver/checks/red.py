from pathlib import Path
import subprocess as sp,shlex,re
out=Path('lab/red').resolve()
out.mkdir(exist_ok=True)
print('test\tlibrary\tresult\tfailed_checks')
for test,old,green in [('s66','s64',['65','66']),('final','s66',['67','68','69','70','71'])]:
    b=Path('build')/test
    link=shlex.split(sp.check_output(['ninja','-t','commands','UnitTests'],text=True,cwd=b).splitlines()[-1].split('&&')[1])
    orig=link.index('libJolt.a')
    for tag in (old,test):
        exe=out/(test+'-'+tag)
        link[orig]=str(Path('build',tag,'libJolt.a').resolve())
        link[link.index('-o')+1]=str(exe)
        sp.run(link,cwd=b,check=True)
        for n in green:
            p=next(Path(__file__).resolve().parents[1].joinpath('optional' if n=='69' else 'patches').glob(n+'-*.patch'))
            name=re.search(r'^\+[ \t]*TEST_CASE\("(\w+)"',p.read_text(),re.M)[1]
            r=sp.run([exe,'--no-colors','--test-case='+name],text=True,stdout=sp.PIPE,stderr=sp.STDOUT,cwd=out)
            (out/f'{tag}-{n}.log').write_text(r.stdout)
            assert 'test cases: 1 |' in ' '.join(r.stdout.split()) and r.returncode in (0,1)
            print(name,tag,'PASS' if r.returncode==0 else 'FAIL',re.search(r'assertions:.+?([0-9]+) failed',r.stdout)[1],sep='\t',flush=True)
            assert r.returncode==(tag==old)
