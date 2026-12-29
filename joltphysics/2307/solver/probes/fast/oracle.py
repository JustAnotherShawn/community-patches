"""Locked, frictionless box, rounded step, yaw only. No engine calls or third-party modules."""
import csv,math,sys
from pathlib import Path
if not __debug__:sys.exit('Use Python with assertions enabled')
source=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parent/'results/phase.tsv'
build=sys.argv[2] if len(sys.argv)>2 else 'r14both-release'
with source.open() as f:
 rows=[r for r in csv.DictReader(f,delimiter='\t') if r['build']==build and r['mode']=='default' and r['body']=='locked' and r['substeps']=='1']
assert len(rows)==64
a,b,h,ra,rb=.498099595,.470848352,.005,.05,.05
R=ra+rb
g=9.81
u=9.74253273
dt=1/60
q_y,q_w=.997607768,-.0691284537
core=(a-ra)*(abs(1-2*q_y*q_y)+abs(2*q_y*q_w))
assert all(abs(float(r['core_half_x'])-core)<1.e-6 for r in rows)
c=(R-h)/R
s=math.sqrt(1-c*c)
x_contact=rb-core-R*s
vx=u*c*c
vy=u*s*c
centripetal=(u*c)**2/R
inward=g*c
assert centripetal>inward
crest_t=R*s/vx
crest_y=vy*crest_t-.5*g*crest_t**2
assert crest_y>h and vy>g*crest_t
assert abs((u*u-vx*vx-vy*vy)-(u*s)**2)<1.e-10
peak_mm=1.e3*vy*vy/(2*g)
print('Continuous locked, perfectly inelastic, isolated first impact')
print('Core horizontal support %.9f m, contact X %.9f m'%(core,x_contact))
print('Unit normal (%.9f, %.9f, 0), outgoing vx %.8f vy %.8f m/s'%(-s,c,vx,vy))
print('Inward acceleration to follow edge %.6f, gravity component %.6f m/s^2'%(centripetal,inward))
print('Rise at top join %.6f mm, continuous peak %.6f mm, kinetic loss %.6f J/kg'%(1.e3*crest_y,peak_mm,.5*(u*s)**2))
d=rows[22]
t=(x_contact-float(d['start_x']))/u
assert abs(t-17*dt)<.00001
print('Phase 22 first contact at %.9f s, %.4f us before tick 17'%(t,1.e6*(17*dt-t)))
print('Discrete check from sampled X, independent of engine contact normal')
print('sample   depth_mm        nx        ny  predicted_vy   actual_vy   predicted_peak_mm    actual_peak_mm')
for i in (22,23,24,25,26,27,28,29,30,31,32,33):
 r=rows[i]
 # In the ideal rounded model the initial lower support keeps the bottom at Y = 0.
 dx=rb-core-float(r['x_before'])
 dy=R-h
 dist=math.hypot(dx,dy)
 assert dx>0 and dist<R
 nx,ny=-dx/dist,dy/dist
 dv=-(nx*u-ny*g*dt)
 v=-g*dt+dv*ny
 expected=1.e3*sum(max(0.,v-j*g*dt)*dt for j in range(60))
 got_v=float(r['vy_after'])
 got_peak=float(r['peak_mm'])
 print('%6d %10.6f %9.6f %9.6f %13.7f %11.7f %19.6f %17.6f'%(i,(R-dist)*1.e3,nx,ny,v,got_v,expected,got_peak))
 assert abs(got_v-v)<.002 and abs(expected-got_peak)<.5
