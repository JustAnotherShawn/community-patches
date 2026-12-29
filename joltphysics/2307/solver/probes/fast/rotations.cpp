// A sliding box arrives beyond the speculative reach of a 5 mm step.
// Optional arguments select updates per 1/60 s and the first and last phase index.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
using namespace JPH;
struct Layers final : BroadPhaseLayerInterface {
    uint GetNumBroadPhaseLayers() const override { return 1; }
    BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer) const override { return BroadPhaseLayer(0); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char *GetBroadPhaseLayerName(BroadPhaseLayer) const override { return "world"; }
#endif
};

static void Run(float rise, float speed, float yaw, float tilt, int axis, bool free) {
    TempAllocatorMalloc tmp; JobSystemSingleThreaded jobs(cMaxPhysicsJobs);
    Layers layers; ObjectVsBroadPhaseLayerFilter filter; ObjectLayerPairFilter pairs;
    PhysicsSystem ps;
    ps.Init(8, 0, 32, 32, layers, filter, pairs);
    ps.SetGravity(Vec3::sZero());
    PhysicsSettings settings=ps.GetPhysicsSettings();
    settings.mLinearCastThreshold=.1f;
    settings.mLinearCastMaxPenetration=.0001f;
    ps.SetPhysicsSettings(settings);
    BodyInterface &bi=ps.GetBodyInterface();
    Quat frame=Quat::sRotation(axis==0? Vec3::sAxisY() : axis==1? Vec3::sAxisZ() : Vec3(2,3,4).Normalized(),tilt);
    Quat q=Quat::sRotation(Vec3::sAxisY(),yaw);
    float core=.45f*(fabsf(cosf(yaw))+fabsf(sinf(yaw)));
    constexpr float radius=.05f;
    bi.CreateAndAddBody(BodyCreationSettings(new BoxShape(Vec3(2,.5f,5),radius),RVec3(frame*Vec3(2,-.5f+rise,0)),frame,EMotionType::Static,0), EActivation::DontActivate);
    float x0=.05f-core-.11f;
    BodyCreationSettings body(new BoxShape(Vec3::sReplicate(.5f),radius),RVec3(frame*Vec3(x0,.5f,0)),frame*q,EMotionType::Dynamic,0);
    body.mFriction=body.mLinearDamping=body.mAngularDamping=body.mRestitution=0;
    body.mLinearVelocity=frame*Vec3(speed,0,0);
    body.mMotionQuality=EMotionQuality::LinearCast;
    if (!free) body.mAllowedDOFs=EAllowedDOFs::TranslationX|EAllowedDOFs::TranslationY|EAllowedDOFs::TranslationZ;
    BodyID id=bi.CreateAndAddBody(body,EActivation::Activate);
    if(ps.Update(1.0f/60,1,&tmp,&jobs)!=EPhysicsUpdateError::None)std::abort();
    Vec3 v=frame.Conjugated()*bi.GetLinearVelocity(id);
    Vec3 p=frame.Conjugated()*Vec3(bi.GetPosition(id));
    std::printf("%.9f\t%.3f\t%.9f\t%.9f\t%d\t%d\t%.9f\t%.9f\t%.9f\n",double(rise),double(speed),double(yaw),double(tilt),axis,int(free),double(v.GetX()),double(v.GetY()),double(x0+speed/60-p.GetX()));
}
int main() {
    RegisterDefaultAllocator(); Factory::sInstance=new Factory; RegisterTypes();
    std::puts("rise\tspeed\tyaw\ttilt\taxis\tfree\tvx\tvy\tlost");
    for(float h:{-.001f,0.0f,.00001f,.000025f,.00005f,.0001f,.0005f,.001f,.005f,.02f})
        for(float speed:{8.0f,9.75f,16.0f})
            for(int az=0;az<8;az++)
                for(int turn=0;turn<36;turn++)
                    for(bool free:{false,true})
                        Run(h,speed,float(az)*.108f,float(1+turn/3)*.271f,turn%3,free);
    UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;
}
