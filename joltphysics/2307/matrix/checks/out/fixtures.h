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
[[maybe_unused]] static Fixture make(int mode,uint64_t i,uint64_t seed) {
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
