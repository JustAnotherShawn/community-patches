#include <chrono>
#include <vector>
// Reproduce stock, PR and current Jolt contacts against a box/segment oracle.
// Usage: probe MODE [count] [offset] [scale] [orders] [seed] [threshold] [printAll]
// 0 two sphere controls, 1 sphere grid, 2 axis-aligned capsule grid,
// 3 tilt grid, 4 random, 5 near face, 6 small rotation, 7 dyadic poses.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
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
 return x;
}
[[maybe_unused]] static V v(Vec3 x){return {x.GetX(),x.GetY(),x.GetZ()};}
[[maybe_unused]] static double norm(V x){return std::sqrt(x[0]*x[0]+x[1]*x[1]+x[2]*x[2]);}
[[maybe_unused]] static void print(V x){for(double y:x) std::printf("\t%.10g",y);}

int main(int argc, char** argv){
 RegisterDefaultAllocator(); Factory::sInstance=new Factory(); RegisterTypes();
 using Clock=std::chrono::steady_clock;
 double checksum=0;
 for(int mode:{4,3,5,0}){
    std::vector<Fixture> poses;
    int n=mode==0?512:8192;
    for(int i=0;i<n;++i)poses.push_back(mode==0?make(3,508858,2308):make(mode,mode==3?i*263ULL:mode==5?i*67ULL:i,2308));
    int loops=mode==0?50:4;
    for(int count=0;count<=loops;count++){

        auto start=Clock::now();
        for(auto &s:poses) {
            BoxShape box(s.h,0.f);box.SetEmbedded();
            CapsuleShape cap(s.half,s.r);cap.SetEmbedded();
            Mat44 b=Mat44::sTranslation(s.c),o=Mat44::sRotation(s.rot);
            for(int reverse=mode==0?1:0;reverse<=1;reverse++){
                ClosestHitCollisionCollector<CollideShapeCollector> col;
                const Shape *a=&box,*c=&cap;
                CollisionDispatch::sCollideShapeVsShape(reverse?c:a,reverse?a:c,Vec3::sOne(),Vec3::sOne(),reverse?o:b,reverse?b:o,SubShapeIDCreator(),SubShapeIDCreator(),CollideShapeSettings(),col);
                if(col.HadHit())checksum+=col.mHit.mPenetrationDepth;
            }
        }
        double ns=std::chrono::duration<double,std::nano>(Clock::now()-start).count()/(n*(mode==0?1:2));
        if(count>0)printf("%d %d %.5f %.5f\n",mode,count,ns,checksum);
    }
 }
 for(int mode:{6,7}) {
    constexpr int n=512;
    for(int pass=0;pass<=5;pass++){
        auto start=Clock::now();
        for(int i=0; i<n; ++i) {
            CylinderShape cy(0.914119601f,0.430315077f,0.f);cy.SetEmbedded();
            SphereShape sp(1.216308f);sp.SetEmbedded();
            Mat44 a=Mat44::sIdentity(),b=Mat44::sTranslation(Vec3(mode==6?0.f:1.0f,0.0874579474f,0));
            ClosestHitCollisionCollector<CollideShapeCollector> col;
            CollisionDispatch::sCollideShapeVsShape(&cy,&sp,Vec3::sOne(),Vec3::sOne(),a,b,SubShapeIDCreator(),SubShapeIDCreator(),CollideShapeSettings(),col);
            if(col.HadHit())checksum+=col.mHit.mPenetrationDepth;
        }
        double ns=std::chrono::duration<double,std::nano>(Clock::now()-start).count()/n;
        if(pass>0)printf("%d %d %.5f %.5f\n",mode,pass,ns,checksum);
    }
 }
 UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;
}
