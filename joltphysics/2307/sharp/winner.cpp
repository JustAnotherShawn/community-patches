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
static int run()
{
    Array<Vec3> input;
    for(int i=0;i<15;++i)
        for(float y:{-.3f,.3f})
            input.push_back(Vec3(.5f*Cos(2*JPH_PI*float(i)/15.f),y,.5f*Sin(2*JPH_PI*float(i)/15.f)));
    Ref<Shape> prism=ConvexHullShapeSettings(input,0.f).Create().Get();
    Vec3 half(.5f,.4f,.3f);
    Ref<Shape> mover=new BoxShape(half,0.f);
    Ref<Shape> floorShape=new BoxShape(Vec3(2,.125f,2),0.f);
    Mat44 m=Mat44::sIdentity();
    m.SetAxisX(Vec3(.669130504131f,.000399999989895f,-.7431448102f));
    m.SetAxisY(Vec3(.525672018528f,-.70710670948f,.472936570644f));
    m.SetAxisZ(Vec3(-.525293529034f,-.70710670948f,-.473356962204f));
    m.SetTranslation(Vec3(-.480827748775f,.794921815395f,.400373131037f));
    const double minY=double(m.GetTranslation().GetY())-double(half.GetX())*std::abs(m.GetAxisX().GetY())
                      -double(half.GetY())*std::abs(m.GetAxisY().GetY())-double(half.GetZ())*std::abs(m.GetAxisZ().GetY());
    const float floorY=float(minY+20.e-6-.125);
    const Mat44 base=Mat44::sTranslation(Vec3(0,floorY,0));
    ShapeCast cast(mover,Vec3::sOne(),m,Vec3(.669130563736f,.000200000009499f,-.743144869804f));
    ShapeCastSettings st;
    st.mBackFaceModeConvex=EBackFaceMode::CollideWithBackFaces;
    st.mReturnDeepestPoint=true;
    std::printf("Reference overlap (um) prism 0.905804 floor %.6f\n",1.e6*(floorY+.125-minY));
    int failures=0;
    for(int mode=0;mode<4;++mode)
    {
        ClosestHitCollisionCollector<CastShapeCollector> col;
        auto test=[&](bool floor) {
            CollisionDispatch::sCastShapeVsShapeWorldSpace(cast,st,floor?floorShape:prism,Vec3::sOne(),ShapeFilter(),floor?base:Mat44::sIdentity(),SubShapeIDCreator(),SubShapeIDCreator(),col);
        };
        test(mode&1);
        if(mode>=2) test(!(mode&1));
        const char *name[]={"prism","floor","prism first","floor first"};
        if(!col.HadHit()) {std::printf("%s: missed\n",name[mode]); ++failures; continue;}
        const auto &hit=col.mHit;
        // The two target surfaces are over 0.2 mm apart in Y.
        const bool onFloor=std::abs(hit.mContactPointOn2.GetY()-(floorY+.125))<5.e-6;
        Vec3 axis=hit.mPenetrationAxis.NormalizedOr(Vec3::sZero());
        double signedDepth=axis.Dot(hit.mContactPointOn1-hit.mContactPointOn2);
        std::printf("%-12s got %-5s fraction %.7g depth_um %.6f signed_um %.6f target_Y %.10g\n",name[mode],onFloor?"floor":"prism",double(hit.mFraction),1.e6*hit.mPenetrationDepth,1.e6*signedDepth,double(hit.mContactPointOn2.GetY()));
        if(hit.mFraction!=0 || onFloor!=(mode!=0)) ++failures;
    }
    return failures;
}
int main()
{
    RegisterDefaultAllocator();Factory::sInstance=new Factory;RegisterTypes();
    int failures=run();
    UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;
    return failures>0;
}
