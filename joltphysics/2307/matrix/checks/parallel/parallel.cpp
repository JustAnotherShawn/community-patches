// Exact reference for parallel sharp cylinders and sharp cylinder vs capsule.
// Usage: parallel [pair=both|cyl|cap] [id=all] [orders=3]. IDs are per family.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>
using namespace JPH;

struct D { double x,y,z; };
static D from(Vec3 v){return {v[0],v[1],v[2]};}
static double length(D v){return std::hypot(std::hypot(v.x,v.z),v.y);}
static D operator-(D a,D b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
static D operator*(D a,double f){return {a.x*f,a.y*f,a.z*f};}

// Product of a disk and interval, dilated by a sphere. Positive inside.
// A zero-radius disk gives the centre line of a capsule.
struct Core {
    double radius,half,dilate;
    double signedDepth(D p) const {
        const double side=radius-std::hypot(p.x,p.z),cap=half-std::abs(p.y);
        return dilate + ((side>=0 && cap>=0) ? std::min(side,cap)
                      : -std::hypot(std::min(side,0.),std::min(cap,0.)));
    }
};
struct Size { float ar,ah,br,bh; };
[[maybe_unused]] static const Size sizes[]={
    {1,1,1,1},{.5,.5,.5,.5},{.25,.25,.25,.25},{2,2,2,2},
    {1,2,.5,1},{.5,1,1,2},{1,.5,.5,.25},{.5,.25,1,.5},
    {.25,2,.125,1},{2,.25,1,.125},{1,1,.25,1},{1,1,1,.25},
    {1,.25,.25,1},{.25,1,1,.25},{.75,1.25,.5,.75}
};
static_assert(sizeof(sizes)/sizeof(Size)==15);
[[maybe_unused]] static Vec3 offset(Core c,int i,const char *&kind) {
    double R=c.radius,H=c.half,A=R+c.dilate,B=H+c.dilate;
    constexpr double e=.015625;
    const double pad[]={-e,-.0009765625,0,.0009765625,e};
    if(i<12){
        const double y[]={0,B*0x1p-18,-B*0x1p-18,B/4,-B/4,B/2,-B/2,
                          B-e,-B+e,B,B+e,-B-e};
        kind=i?"coaxial":"center";
        return Vec3(0,float(y[i]),0);
    }
    const int angle=(i-12)/61, t=(i-12)%61;
    const double dx[]={1,0,-1,0,.6,-.8,-12./13,5./13};
    const double dz[]={0,1,0,-1,.8,.6,-5./13,-12./13};
    double rho,y;
    if(t<25){
        // Equal side and end distances, perturbed toward either feature.
        kind="tie";
        double margin=std::min(R,H)*((t/5)*2+1)/10.;
        rho=R-margin; y=H-margin+pad[t%5];
    } else if(t<46) {
        kind="near_axis";
        const double radial[]={0x1p-22,0x1p-18,0x1p-14,0x1p-10,0x1p-7,0x1p-4,.25};
        const double axial[]={0,0x1p-13,.375};
        rho=A*radial[(t-25)/3];y=B*axial[(t-25)%3];
    } else if(t<51) {
        kind="side"; rho=A+pad[t-46]; y=.3125*H;
    } else if(t<56) {
        kind="cap"; rho=.3125*R; y=B+pad[t-51];
    } else {
        kind="rim"; rho=R+.6*(c.dilate+pad[t-56]); y=H+.8*(c.dilate+pad[t-56]);
    }
    if((angle+t)%2) y=-y;
    return Vec3(float(rho*dx[angle]),float(y),float(rho*dz[angle]));
}
#ifdef HOLDOUT
#include "holdout.h"
constexpr int nPoses=15000;
#else
constexpr int nPoses=7500;
#endif
int main(int argc,char **argv) {
    const char *pair=argc>=2?argv[1]:"both";
    int id=argc>=3?std::atoi(argv[2]):-1,orders=argc>=4?std::atoi(argv[3]):3;
    if(id < -1 || id >=nPoses || orders<1 || orders>3 ||
        (std::strcmp(pair,"both") && std::strcmp(pair,"cyl") && std::strcmp(pair,"cap"))) return 2;
    RegisterDefaultAllocator();Factory::sInstance=new Factory();RegisterTypes();
    std::puts("pair\tid\trev\tkind\tar\tah\tbr\tbh\tx\ty\tz\thit\texpect\tdepth\tresidual\tsurfA\tsurfB\taxisLen\tax\tay\taz");
    for(int cap=0;cap<2;++cap){
        const char *name=cap?"cap":"cyl";
        if(std::strcmp(pair,"both") && std::strcmp(pair,name)) continue;
        for(int k=id<0?0:id;k< (id<0?nPoses:id+1);++k){
#ifdef HOLDOUT
            Stream rng{0x8e22df38c3aac21bULL ^ (uint64_t(k+cap*nPoses)*0xd2b74407b1ce6e93ULL)};
            const Size s=heldSize(rng,k);
#else
            const Size s=sizes[k/500];
#endif
            const Core a{s.ar,s.ah,0},b{cap?0.f:s.br,s.bh,cap?s.br:0.f};
            // Both cores are centred, symmetric and parallel. Their Minkowski
            // difference adds the disk and interval sizes independently.
            const Core ref{a.radius+b.radius,a.half+b.half,a.dilate+b.dilate};
            const char *kind;
#ifdef HOLDOUT
            Vec3 p=heldOffset(rng,ref,k,kind);
#else
            Vec3 p=offset(ref,k%500,kind);
#endif
            D d=from(p);
            const double expected=ref.signedDepth(d);
            CylinderShape left(s.ah,s.ar,0),right(s.bh,s.br,0);
            CapsuleShape round(s.bh,s.br);
            left.SetEmbedded();right.SetEmbedded();round.SetEmbedded();
            const Shape *A=&left,*B=cap?static_cast<const Shape*>(&round):static_cast<const Shape*>(&right);
            Mat44 o=Mat44::sIdentity(),q=Mat44::sTranslation(p);
            for(int rev=0;rev<2;++rev) if(orders&(1<<rev)){
                ClosestHitCollisionCollector<CollideShapeCollector> col;
                CollisionDispatch::sCollideShapeVsShape(rev?B:A,rev?A:B,Vec3::sOne(),Vec3::sOne(),
                  rev?q:o,rev?o:q,SubShapeIDCreator(),SubShapeIDCreator(),CollideShapeSettings(),col);
                double depth=0,res=expected,sa=0,sb=0,n=0;
                D axis{};
                if(col.HadHit()){
                    auto hit=rev?col.mHit.Reversed():col.mHit;
                    depth=hit.mPenetrationDepth;
                    axis=from(hit.mPenetrationAxis);n=length(axis);
                    if(n>0)axis=axis*(1/n);
                    res=ref.signedDepth(d-axis*(-depth));
                    sa=std::abs(a.signedDepth(from(hit.mContactPointOn1)));
                    sb=std::abs(b.signedDepth(from(hit.mContactPointOn2)-d));
                }
                std::printf("%s\t%d\t%d\t%s\t%g\t%g\t%g\t%g\t%.17g\t%.17g\t%.17g\t%d\t%.17g\t%.17g\t%.17g\t%.17g\t%.17g\t%.17g\t%.17g\t%.17g\t%.17g\n",
                            name,k,rev,kind,s.ar,s.ah,s.br,s.bh,d.x,d.y,d.z,int(col.HadHit()),expected,depth,res,sa,sb,n,axis.x,axis.y,axis.z);
            }
        }
    }
    UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;
}
