// Public Jolt dispatch with a sphere and a sharp finite cylinder. Compare to its analytic distance field.
#include "out/fixtures.h"
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
int main(int argc,char**argv){
 RegisterDefaultAllocator(); Factory::sInstance=new Factory(); RegisterTypes();
 float s=std::atof(argv[1]);
 Rng g{20261228}; int bad=0,miss=0;
 puts("id\trev\texpected\tdepth\tresidual\taxis_x\taxis_y\taxis_z\thalf\tR\tr\tx\ty\tz");
 for(int i=0;i<40000;i++){
   float h=s*(.125f+g.unit()*1.375f),R=s*(.125f+g.unit()*1.375f),r=s*(.125f+g.unit()*1.375f);
   Vec3 p{g.pm()*R,g.pm()*h,g.pm()*R};
   if(i%4==0)p*=2.25f;
   if(i%4==1)p=Vec3(std::ldexp(p[0],-14),p[1],0);
   if(i%4==2)p=Vec3(0,p[1],0);
   if(argc>=3 && i!=std::atoi(argv[2]))continue;
   auto overlap=[=](double x,double y,double z){double radial=std::hypot(x,z)-R, cap=std::abs(y)-h;
     return (r-(std::hypot(std::max(0.,radial),std::max(0.,cap))+std::min(0.,std::max(radial,cap))))/s;};
   double d0=overlap(p[0],p[1],p[2]);
   CylinderShape cy(h,R,0.f);cy.SetEmbedded();
   SphereShape sp(r);sp.SetEmbedded();
   Mat44 a=Mat44::sIdentity(),b=Mat44::sTranslation(p);
   for(int rev=0;rev<2;rev++){
     if(argc>=4 && rev!=std::atoi(argv[3]))continue;
     ClosestHitCollisionCollector<CollideShapeCollector> col;
     const Shape *c=&cy,*q=&sp;
     CollisionDispatch::sCollideShapeVsShape(rev?q:c,rev?c:q,Vec3::sOne(),Vec3::sOne(),rev?b:a,rev?a:b,SubShapeIDCreator(),SubShapeIDCreator(),CollideShapeSettings(),col);
     double d=0,res=d0;Vec3 v=Vec3::sZero();
     if(col.HadHit()){
       auto hit=rev?col.mHit.Reversed():col.mHit;
       d=hit.mPenetrationDepth/s;v=hit.mPenetrationAxis.NormalizedOr(Vec3::sZero());
       res=overlap(p[0]+d*s*v[0],p[1]+d*s*v[1],p[2]+d*s*v[2]);
     }else if(d0>.01)++miss;
     if(argc>=3 || !std::isfinite(d+res)||std::abs(d-std::max(0.,d0))>.01||res>.01){
       ++bad; printf("%d\t%d\t%.10g\t%.10g\t%.10g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\n",i,rev,d0,d,res,v[0],v[1],v[2],h,R,r,p[0],p[1],p[2]);
     }
   }
 }
 if(argc<3)fprintf(stderr,"scale=%g n=80000 bad=%d misses=%d\n",s,bad,miss);
 UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;
}
