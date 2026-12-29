"""Inputs for the matched sweep. Layouts use the zero-based numbering printed by stairs.cpp."""
layouts = ['0 0.5 0.5 0.5', '0 3 2.03 3.97', '3.97 2.03 3 0', '0 0.5 1 1.5', '1.5 1 0.5 0', '0 0.9 0 0.9 0',
           '0 0.05 0.1 0.15 0.2', '0 5 10 15', '0 0 0 0', '0 0.3 2.5 0.3 0']
tests=dict(free={},locked=dict(LOCK=1),freerev=dict(REVERSE=1),lockedrev=dict(LOCK=1,REVERSE=1),freecut=dict(SUB=3),lockedcut=dict(LOCK=1,SUB=3),narrow=dict(WIDTH=.2),lockednarrow=dict(WIDTH=.2,LOCK=1),slop1=dict(SLOP=.001),kin=dict(KIN=1),sharp=dict(SHARP=1),steps2=dict(STEPS=2),tilt2=dict(TILT=2),friction=dict(MU=.2))
rows=[(n,1,opts) for n,opts in tests.items()]+[('cut'+str(lock)+str(rev),seed,dict({'SUB':3},**({'LOCK':1} if lock else {}),**({'REVERSE':1} if rev else {})))for lock in (0,1)for rev in (0,1) for seed in (101,112)]
tests.update({k:v for k,seed,v in rows})
