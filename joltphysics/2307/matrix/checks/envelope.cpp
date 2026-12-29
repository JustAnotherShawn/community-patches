// Reproduce stock, PR and current Jolt contacts against a box/segment oracle.
// Usage: probe MODE [count] [offset] [scale] [orders] [seed] [threshold] [printAll]
// 0 two sphere controls, 1 sphere grid, 2 axis-aligned capsule grid,
// 3 tilt grid, 4 random, 5 near face, 6 small rotation, 7 dyadic poses.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <Jolt/Geometry/EPAPenetrationDepth.h>
#include "oracle.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cmath>
using namespace JPH;
using oracle::V;
struct Rng {
 uint64_t s;
 uint32_t next(){
    uint64_t x=(s+=0x9e3779b97f4a7c15ULL);
    x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;
    x=(x^(x>>27))*0x94d049bb133111ebULL;
    return (x^(x>>31))>>32;
 }
 float unit(){return float(next()>>8)*0x1p-24f;}
 float pm(){return 2*unit()-1;}
 float grid(){return (int(next()%31)-15)/16.0f;}
};
struct Fixture {
 Vec3 h=Vec3::sOne(), c=Vec3::sZero();
 Quat rot=Quat::sIdentity();
 float r=1, half=1;
};
static Fixture make(int mode,uint64_t i,uint64_t seed) {
 Fixture x; Rng g{seed+uint64_t(i)*0xd2b74407b1ce6e93ULL};
 auto coord=[](uint64_t n){return (int(n%31)-15)/16.0f;};
 if(mode==0) { x.half=0; x.c=i? Vec3(-0.1875f,-0.0625f,-0.625f):Vec3(0.625f,0.5f,0.125f); }
 if(mode>=1 && mode<=3) {
    x.c=Vec3(coord(i),coord(i/31),coord(i/961));
    auto t=i/29791;
    if(mode==1) x.half=0;
    if(mode==2) { x.r=std::ldexp(1.0f,-int(t%4)); x.half=std::ldexp(1.0f,1-int((t/4)%5)); }
    if(mode==3) {
     x.r=(t%2)?1.0f:0.5f; x.half=(t/2)%2?1.0f:0.5f;
     x.rot=Quat::sRotation(Vec3::sAxisZ(),std::ldexp(1.0f,-int(7+((t/4)%19))));
    }
 }
 if(mode==4 || mode==6 || mode==7) {
    if(mode==7) { x.c={g.grid(),g.grid(),g.grid()};x.r=(1+g.next()%16)/16.f;x.half=(1+g.next()%24)/16.f; }
    else {
      if(g.next()&1) x.h={0.1f+g.unit()*1.4f,0.1f+g.unit()*1.4f,0.1f+g.unit()*1.4f};
      x.r=0.05f+g.unit(); x.half=0.05f+2*g.unit();
      x.c=Vec3(g.pm(),g.pm(),g.pm())*x.h*((i%8==0)?2.25f:1.0f);
    }
    Vec3 axis=Vec3(g.pm(),g.pm(),g.pm()).NormalizedOr(Vec3::sAxisZ());
    float angle=mode==4?g.pm()*JPH_PI:(mode==7?0:std::ldexp(g.pm(),-int(g.next()%23+2)));
    x.rot=Quat::sRotation(axis,angle);
 }
 if(mode==5){
    float b=std::ldexp(1.0f,-int(5+i%19)); x.r=.5f;
    x.rot=Quat::sRotation(Vec3::sAxisZ(),-JPH_PI*.5f-b);
    x.c=-Vec3(coord(i/19),1+coord(i/(19*31))*b,1+coord(i/(19*961))*b);
 }
 if (mode==8 || mode==9 || mode==10 || mode==11) {
    x.h={.25f+g.unit()*1.75f, .25f+g.unit()*1.75f, .25f+g.unit()*1.75f};
    x.half=.125f+g.unit()*1.875f;
    x.r=.125f+g.unit()*1.375f;
    Vec3 axis{g.pm(),g.pm(),g.pm()}; axis=axis.NormalizedOr(Vec3::sAxisX());
    int pow=3+int(g.next()%22);
    float angle=g.pm()*(mode==8||mode==11?std::ldexp(1.f,-pow):JPH_PI);
    x.rot=Quat::sRotation(axis,angle);
    x.c=Vec3{g.pm(),g.pm(),g.pm()}*x.h;
    if(mode==9||mode==10) x.c*=i%2?2.5f:1.0f;
    if(mode==11) {
        float b=std::ldexp(1.f,-pow);
        x.rot=Quat::sRotation(Vec3::sAxisZ(),-JPH_PI/2 + angle);
        x.c=Vec3{g.pm()*x.h.GetX(), x.h.GetY()+g.pm()*b, x.h.GetZ()+g.pm()*b};
    }
 }
 return x;
}
static V v(Vec3 x){return {x.GetX(),x.GetY(),x.GetZ()};}
static double norm(V x){return std::sqrt(x[0]*x[0]+x[1]*x[1]+x[2]*x[2]);}
static void print(V x){for(double y:x) std::printf("\t%.10g",y);}
int main(int argc, char **argv){
 auto num=[&](int i,uint64_t d){return i<argc?strtoull(argv[i],nullptr,0):d;};
 int mode=int(num(1,0)); uint64_t n=num(2,mode?29791:2),offset=num(3,0);
 float scale=argc>4?float(atof(argv[4])):1;
 int orders=int(num(5,3)); uint64_t seed=num(6,2308);
 double threshold=argc>7?atof(argv[7]):0.01; bool all=num(8,!mode);
 RegisterDefaultAllocator(); Factory::sInstance=new Factory(); RegisterTypes();
 long tested=0,fail=0,wrong=0,left=0,bad_contact=0,disagree=0,nonfinite=0;
 double worst=0,largest=0;
 std::puts("id\trev\thit\texpected\tdepth\tresidual\twitness_error\tax\tay\taz\thx\thy\thz\tbox_x\tbox_y\tbox_z\thalf\tradius\tux\tuy\tuz\tpx\tpy\tpz\taxis_len\tupper");
 for(uint64_t i=offset;i<offset+n;++i){
   Fixture s=make(mode,i,seed);
   Vec3 h=s.h*scale, center=s.c*scale;
   float r=s.r*scale,hh=s.half*scale;
   float bevel=mode==10?.125f*scale:0; BoxShape box(h,bevel); box.SetEmbedded(); SphereShape sphere(r);sphere.SetEmbedded();
   CapsuleShape cap(hh>0?hh:scale,r);cap.SetEmbedded();
   const Shape*other=hh>0?static_cast<const Shape*>(&cap):static_cast<const Shape*>(&sphere);
   Mat44 b=Mat44::sTranslation(center),o=Mat44::sRotation(s.rot);
   V u=v(o.GetAxisY()),a{},z{},hv=v(h-Vec3::sReplicate(std::min(bevel,cDefaultConvexRadius))),cv=v(center);
   for(int k=0;k<3;k++){a[k]=-cv[k]-u[k]*hh; z[k]=-cv[k]+u[k]*hh;}
   bevel=std::min(bevel,cDefaultConvexRadius);
   double expected=oracle::signed_depth(hv,a,z,double(r)+bevel)/scale;
   double upper=bevel?oracle::signed_depth(v(h),a,z,r)/scale:expected;
   for(int reverse=0;reverse<=1;++reverse) if(orders & (1<<reverse)){
     ++tested;
     ClosestHitCollisionCollector<CollideShapeCollector> col;
     CollisionDispatch::sCollideShapeVsShape(reverse?other:&box,reverse?&box:other,Vec3::sOne(),Vec3::sOne(),reverse?o:b,reverse?b:o,SubShapeIDCreator(),SubShapeIDCreator(),CollideShapeSettings(),col);
     const bool hit=col.HadHit();
     double d=0,res=expected,witness=0,len=0;
     V axis{},pt{};
     if(hit) {
        auto result=reverse?col.mHit.Reversed():col.mHit;
        axis=v(result.mPenetrationAxis);len=norm(axis)/scale;
        V shift{};
        for(int k=0;k<3;++k){axis[k]/=len*scale;shift[k]=axis[k]*result.mPenetrationDepth;}
        d=result.mPenetrationDepth/scale;
        pt=v(result.mContactPointOn2);
        res=len>0 && std::isfinite(d+len)? oracle::residual(hv,a,z,double(r)+bevel,shift)/scale:expected;
        double along=std::clamp(u[0]*pt[0]+u[1]*pt[1]+u[2]*pt[2],-double(hh),double(hh));
        V diff{};for(int k=0;k<3;++k)diff[k]=pt[k]-u[k]*along;
        witness=std::abs(norm(diff)-r)/scale;
     }
     const double delta=std::max({0.,d-std::max(upper,0.),std::max(expected,0.)-d});
     bool nc=hit&&!std::isfinite(d+res+witness+len+axis[0]+axis[1]+axis[2]);
     bool penetration=(res>threshold), depth=delta>threshold;
     bool classification=hit?upper<-0.0001:expected>0.0001;
     if(nc||depth||penetration)++fail;
     wrong+=depth;left+=penetration;bad_contact+=witness>threshold;disagree+=classification;nonfinite+=nc;
     worst=std::max(worst,res);largest=std::max(largest,delta);
     if(all||nc||depth||penetration||witness>threshold||classification){
       printf("%llu\t%d\t%d\t%.10g\t%.10g\t%.10g\t%.10g",(unsigned long long)i,reverse,hit,expected,d,res,witness);
       print(axis);print(hv);print(cv);printf("\t%.10g\t%.10g",hh,r);print(u);print(pt);printf("\t%.10g\t%.10g\n",len,upper);
     }
   }
 }
 fprintf(stderr,"mode=%d n=%ld errors=%ld depth=%ld overlap=%ld contact=%ld hits_wrong=%ld nonfinite=%ld worst_res=%.9g worst_delta=%.9g\n",mode,tested,fail,wrong,left,bad_contact,disagree,nonfinite,worst,largest);
 UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;
}
