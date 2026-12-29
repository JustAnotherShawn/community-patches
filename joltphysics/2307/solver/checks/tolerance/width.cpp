#include <Jolt/Jolt.h>
// One discrete joint test on a static compound. All lengths in metres.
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

#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
// Reproduce one discrete step, changing only the rear height, leading edge
// phase, tile order, freedom to rotate, speed, and joint height or gap.
static void Run(float half_width, float rear, float step, float gap, float offset, float speed, bool reverse, bool locked)
{
    TempAllocatorMalloc tmp;
    JobSystemSingleThreaded jobs(cMaxPhysicsJobs);
    Layers layers;
    ObjectVsBroadPhaseLayerFilter filter;
    ObjectLayerPairFilter pairs;
    PhysicsSystem ps;
    ps.Init(8, 0, 32, 32, layers, filter, pairs);
    BodyInterface &bi = ps.GetBodyInterface();
    StaticCompoundShapeSettings floor;
    floor.SetEmbedded();
    for (int j = -1; j <= 1; ++j)
    {
        int i = reverse? -j : j;
        float x = 0.375f * float(i) - 0.1875f + (i > 0? gap : 0);
        float y = -0.5f + (i < 0? rear : i > 0? step : 0);
        floor.AddShape(Vec3(x, y, 0), Quat::sIdentity(), new BoxShape(Vec3(0.1875f, 0.5f, half_width), 0.03f));
    }
    bi.CreateAndAddBody(BodyCreationSettings(&floor, RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, 0), EActivation::DontActivate);
    BodyCreationSettings box(new BoxShape(Vec3::sReplicate(0.25f), 0), RVec3(-0.25f - offset, 0.25f, 0), Quat::sIdentity(), EMotionType::Dynamic, 0);
    box.mLinearVelocity = Vec3(speed,0,0);
    box.mFriction = box.mRestitution = box.mLinearDamping = box.mAngularDamping = 0;
    if (locked)
        box.mAllowedDOFs = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ;
    BodyID id = bi.CreateAndAddBody(box, EActivation::Activate);
    if (ps.Update(1.0f/60, 1, &tmp, &jobs) != EPhysicsUpdateError::None)
        std::abort();
    Vec3 v = bi.GetLinearVelocity(id);
    std::printf("%g %.6f %.6f %.6f %.6f %.2f %d %d %.9g %.9g\n",half_width,rear,step,gap,offset,speed,int(reverse),int(locked),v.GetX(),v.GetY());
}
int main()
{
    RegisterDefaultAllocator();
    Factory::sInstance = new Factory;
    RegisterTypes();
    puts("width rear step gap offset speed reverse locked vx vy");
    for (float width : {1.f, 8.f, 32.f, 128.f, 512.f, 1024.f})
        for (float step : {0.f, .000001f, .000005f, .000010f, .000020f, .000030f, .000100f, .001f})
            for (float gap : {0.f, .00005f, .00009f, .00011f, .00025f, .00050f, .001f})
                for (float offset : {.0001f, .001f, .003f, .005f, .008f})
                    for (float speed : {.5f, 2.f, 5.f, 9.f})
                        for (bool reverse : {false,true})
                            for (bool locked : {false,true})
                                Run(width,-.001f,step,gap,offset,speed,reverse,locked);
    UnregisterTypes();
    delete Factory::sInstance;
}
