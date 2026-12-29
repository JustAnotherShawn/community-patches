// Two simultaneous zero-time overlaps. Which target wins the closest-hit query?
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <cmath>
#include <cstdio>
using namespace JPH;
static Ref<Shape> FineHull(const Array<Vec3> &p) { ConvexHullShapeSettings s(p, 0.0f); s.mHullTolerance = 1.0e-5f; return s.Create().Get(); } // keeps every point of a ring with many sides
static Ref<Shape> Lens() { Array<Vec3> p; for (int ring = 0; ring < 3; ++ring) for (int k = 0; k < 8 * (ring + 1); ++k) { float rr = 0.5f * float(3 - ring) / 3.0f, a = 2 * JPH_PI * (float(k) + 0.37f * float(ring)) / float(8 * (ring + 1)), y = 0.004f * (1.0f - rr * rr / 0.25f); p.push_back(Vec3(rr * Cos(a), y, rr * Sin(a))); p.push_back(Vec3(rr * Cos(a + 0.2f), -0.7f * y - 0.001f, rr * Sin(a + 0.2f))); } return FineHull(p); }
// Lens pose from the regression. Add a second target with known, deeper overlap.
// Distinct target IDs let us check the collector without relying on its reported depth.
static int run()
{
    Ref<Shape> lens=Lens();
    const ConvexHullShape *h=static_cast<const ConvexHullShape *>(lens.GetPtr());
    const Mat44 m = Mat44::sRotationTranslation(Quat(-0.30637005f, 0.567248523f, -0.764229596f, -0.0178799015f), Vec3(-0.00468940753f, 0.457265288f, 0.0152446199f));
    const Vec3 normal(0.002613045f, -0.999966442f, -0.007764506f);
    const Vec3 tangent(0.713646976f, -0.00357433658f, 0.700496408f);
    auto project=[](Vec3Arg x,Vec3Arg n){return DVec3(x).Dot(DVec3(n));};
    double minY=1e100,maxProjection=-1e100,minProjection=1e100;
    for(uint i=0;i<h->GetNumPoints();++i){
        Vec3 v=h->GetPoint(i);
        DVec3 w=DVec3(m.GetTranslation())+DVec3(m.GetAxisX())*double(v.GetX())+DVec3(m.GetAxisY())*double(v.GetY())+DVec3(m.GetAxisZ())*double(v.GetZ());
        minY=std::min(minY,w.GetY());
        maxProjection=std::max(maxProjection,w.Dot(DVec3(normal)));
        minProjection=std::min(minProjection,project(v,normal));
        if (std::abs(w.GetX())>1 || std::abs(w.GetZ())>1)return 99;
    }
    Ref<Shape> floor=new BoxShape(Vec3(2,.125f,2),0.f);
    ShapeCast cast(lens,Vec3::sOne(),m,tangent+0.002f*normal);
    ShapeCastSettings settings;
    settings.mBackFaceModeConvex=EBackFaceMode::CollideWithBackFaces;
    settings.mReturnDeepestPoint=true;
    const double upper=1.e6*(maxProjection-minProjection)/DVec3(normal).Length();
    printf("lens upper bound %.7f um\n",upper);
    if(!(upper>0 && upper<0.6))return 99;
    int failed=0;
    for (int depth : {5,10,20,40,80}) {
        const float y=float(minY+depth*1.e-6-0.125);
        const Mat44 base=Mat44::sTranslation(Vec3(0,y,0));
        double actual=1.e6*(double(y)+.125-minY);
        if(std::abs(actual-depth)>.02 || actual<=upper)return 99;
        for(int mode=0;mode<4;++mode){
            ClosestHitCollisionCollector<CastShapeCollector> col;
            auto add=[&](bool plane) {
                CollisionDispatch::sCastShapeVsShapeWorldSpace(cast,settings,plane?floor:lens,Vec3::sOne(),ShapeFilter(),plane?base:Mat44::sIdentity(),SubShapeIDCreator(),SubShapeIDCreator().PushID(plane?1:0,1),col);
            };
            add(mode&1);if(mode>=2)add(!(mode&1));
            if(!col.HadHit()||col.mHit.mFraction!=0) return 98;
            bool won=(col.mHit.mSubShapeID2.GetValue()&1)!=0;
            if(mode<2 && won!=(mode==1))return 97;
            if(mode>=2&&!won)++failed;
            printf("floor_um %.5f mode %d winner %s depth_um %.6f\n",actual,mode,won?"floor":"lens",1.e6*col.mHit.mPenetrationDepth);
        }
    }
    printf("wrong winner %d of 10\n",failed);
    return failed;
}
int main(){RegisterDefaultAllocator();Factory::sInstance=new Factory;RegisterTypes();int errors=run();UnregisterTypes();delete Factory::sInstance;return errors;}
