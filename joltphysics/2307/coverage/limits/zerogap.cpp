// zerogap <count> <seed> : GetClosestPoints between a point, small box or capsule core and a long or huge box. Counts real gaps that are reported as 0 ("touching"), by size of the gap relative to the largest
// distance in play, and wrong distances. The exact distance (point or segment or box corners against a box) comes from an alternating projection in double, bounded from below by the plane through both points.
#include <Jolt/Jolt.h>
#include <Jolt/Geometry/GJKClosestPoint.h>
#include <Jolt/Geometry/ConvexSupport.h>
#include <Jolt/Geometry/AABox.h>
#include <Jolt/Math/Quat.h>
#include "ref.h"
#include <random>
#include <cstdio>
using namespace JPH;using D3=ref::D3;
static D3 dd(Vec3 v){return{double(v.GetX()),double(v.GetY()),double(v.GetZ())};}
int main(int c,char**v){RegisterDefaultAllocator();long n=atol(v[1]);const char*kn[]={"point","small box","edge segment"};const double sizes[]={1,10,100,1000,4000};
 for(int k=0;k<3;++k)for(double L:sizes){std::mt19937_64 g(atol(v[2])*10+k);std::uniform_real_distribution<double>U(0,1);auto pm=[&]{return 2*U(g)-1;};long q=0,zero=0,big=0,wrong=0,far=0;double wz=0,wzr=0,wd=0;
  for(long i=0;i<n;++i){int form=int(U(g)*3);Vec3 h=form==0?Vec3(float(L),float(0.5*(0.1+U(g))),float(0.5*(0.1+U(g)))):form==1?Vec3(float(L),float(0.5*(0.1+U(g))),float(L*U(g))):Vec3(float(L*U(g)),float(L*U(g)),float(L*U(g)));h=Vec3::sMax(h,Vec3::sReplicate(0.05f));
   Quat R=Quat(float(pm()),float(pm()),float(pm()),float(pm())).Normalized();if(U(g)<0.3)R=Quat::sIdentity();if(U(g)<0.3)R=Quat::sRotation(Vec3::sAxisY(),DegreesToRadians(float(15*int(U(g)*24))));
   Vec3 s=k==0?Vec3::sZero():k==1?Vec3(float(0.05+U(g)),float(0.05+U(g)),float(0.05+U(g))):Vec3(float(0.1+U(g)),0,0);Quat Q=Quat(float(pm()),float(pm()),float(pm()),float(pm())).Normalized();if(U(g)<0.3)Q=R;
   double gap=std::pow(10.0,-4+4.3*U(g));int ax=int(U(g)*3);double e[3]={h.GetX(),h.GetY(),h.GetZ()},p[3];for(int j=0;j<3;++j)p[j]=pm()*e[j];if(U(g)<0.4)for(int j=0;j<3;++j)if(U(g)<0.4)p[j]=U(g)<0.5?e[j]:-e[j];
   Vec3 loc=(R.Conjugated()*Q)*Vec3::sAxisX(),lo2=(R.Conjugated()*Q)*Vec3::sAxisY(),lo3=(R.Conjugated()*Q)*Vec3::sAxisZ();double ext=std::abs(loc[ax]*s.GetX())+std::abs(lo2[ax]*s.GetY())+std::abs(lo3[ax]*s.GetZ());p[ax]=(U(g)<0.5?-1:1)*(e[ax]+gap+ext);
   Vec3 off=U(g)<0.5?Vec3::sZero():Vec3(float(20*pm()),float(20*pm()),float(20*pm()));Mat44 mB=Mat44::sRotationTranslation(R,off),mA=Mat44::sRotationTranslation(Q,mB*Vec3(float(p[0]),float(p[1]),float(p[2])));
   AABox box(-h,h),small(-s,s);TransformedConvexObject B(mB,box);TransformedConvexObject A(mA,small);
   // exact distance
   D3 X=dd(mB.GetAxisX()),Y=dd(mB.GetAxisY()),Z=dd(mB.GetAxisZ()),O=dd(mB.GetTranslation()),x=dd(mA.GetAxisX()),y=dd(mA.GetAxisY()),z=dd(mA.GetAxisZ()),o=dd(mA.GetTranslation());auto cl=[&](D3 p,D3 O,D3 X,D3 Y,D3 Z,Vec3 h){D3 d=p-O;double a=std::clamp(ref::dot(d,X),-double(h.GetX()),double(h.GetX())),b=std::clamp(ref::dot(d,Y),-double(h.GetY()),double(h.GetY())),c=std::clamp(ref::dot(d,Z),-double(h.GetZ()),double(h.GetZ()));return O+a*X+b*Y+c*Z;};
   D3 a=o,b=cl(a,O,X,Y,Z,h);double up=0,low=0;auto sup=[](D3 n,D3 X,D3 Y,D3 Z,Vec3 h){return std::abs(ref::dot(n,X))*h.GetX()+std::abs(ref::dot(n,Y))*h.GetY()+std::abs(ref::dot(n,Z))*h.GetZ();};
   for(int it=0;it<20000;++it){a=cl(b,o,x,y,z,s);b=cl(a,O,X,Y,Z,h);D3 d=a-b;up=std::sqrt(ref::dot(d,d));if(up<1e-9)break;D3 u=(1/up)*d;low=ref::dot(u,o-O)-sup(u,x,y,z,s)-sup(u,X,Y,Z,h);if(up-low<1e-6)break;}
   if(up<5e-5||up-low>1e-5)continue;++q;double Ymax=L*1.8+22;GJKClosestPoint gjk;Vec3 V=U(g)<0.5?Vec3::sAxisX():Vec3(float(pm()),float(pm()),float(pm())).NormalizedOr(Vec3::sAxisX()),pa,pb;float dq=gjk.GetClosestPoints(A,B,1.0e-4f,FLT_MAX,V,pa,pb);
   if(dq==0){if(up>2e-4){++zero;wz=std::max(wz,up);wzr=std::max(wzr,up/Ymax);if(up>0.01)++big;if(up>0.1)++far;}}else{double er=std::abs(std::sqrt(double(dq))-up);wd=std::max(wd,er);if(er>1e-3)++wrong;}}
  printf("%-13s size %5g m: n %7ld | real gap called touching %6ld, over 1 cm %5ld, over 10 cm %4ld, largest %.3g m (1/%.0f of the size) | distance off >1 mm %5ld worst %.3g m\n",kn[k],L,q,zero,big,far,wz,wzr>0?1/wzr:0,wrong,wd);}}
