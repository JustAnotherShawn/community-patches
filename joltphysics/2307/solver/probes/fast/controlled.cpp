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
struct Hits final : ContactListener {
    int frame = 0;
    void Log(const ContactManifold &m) const {
        if (frame < 15 || frame > 19 || !std::getenv("TRACE")) return;
        Vec3 n = m.mWorldSpaceNormal;
        std::printf("hit %d depth_mm %.6f n %.6f %.6f %.6f\n", frame, 1000.0 * m.mPenetrationDepth, double(n.GetX()), double(n.GetY()), double(n.GetZ()));
    }
    void OnContactAdded(const Body &, const Body &, const ContactManifold &m, ContactSettings &) override { Log(m); }
    void OnContactPersisted(const Body &, const Body &, const ContactManifold &m, ContactSettings &) override { Log(m); }
};
static void Run(int steps, float offset) {
    TempAllocatorMalloc tmp; JobSystemSingleThreaded jobs(cMaxPhysicsJobs);
    Layers layers; ObjectVsBroadPhaseLayerFilter filter; ObjectLayerPairFilter pairs; Hits hits;
    PhysicsSystem ps;
    ps.Init(8, 0, 64, 64, layers, filter, pairs);
    ps.SetContactListener(&hits);
    if (auto c=std::getenv("CCD")) {
        auto settings=ps.GetPhysicsSettings(); settings.mLinearCastThreshold=std::atof(c);
        if(auto p=std::getenv("CASTP")) settings.mLinearCastMaxPenetration=std::atof(p);
        ps.SetPhysicsSettings(settings);
    }
    if (auto d=std::getenv("SPEC")) {
        auto settings=ps.GetPhysicsSettings(); settings.mSpeculativeContactDistance=std::atof(d);
        ps.SetPhysicsSettings(settings);
    }
    if(std::getenv("NO_CACHE")) {auto settings=ps.GetPhysicsSettings(); settings.mUseBodyPairContactCache=false;ps.SetPhysicsSettings(settings);}
    if(std::getenv("NO_REDUCE")) {auto settings=ps.GetPhysicsSettings(); settings.mUseManifoldReduction=false;ps.SetPhysicsSettings(settings);}
    if (auto d=std::getenv("SLOP")) {
        auto settings=ps.GetPhysicsSettings(); settings.mPenetrationSlop=std::atof(d);
        ps.SetPhysicsSettings(settings);
    }
    BodyInterface &bi = ps.GetBodyInterface();
    const float rise = 0.001f * (std::getenv("MM") ? std::atof(std::getenv("MM")) : 5.0f), a = 0.498099595f, b = 0.470848352f;
    StaticCompoundShapeSettings floor;
    for (int sign : {-1, 1})
        floor.AddShape(Vec3(20.0f * float(sign), -0.5f + (sign > 0 ? rise : 0.0f), 0), Quat::sIdentity(), new BoxShape(Vec3(20, 0.5f, 60), 0.05f));
    bi.CreateAndAddBody(BodyCreationSettings(floor.Create().Get(), RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, 0), EActivation::DontActivate);
    BodyCreationSettings box(new BoxShape(Vec3(a, b, a), 0.05f), RVec3(-3.22179365f + offset, b, -1.86010349f),
        Quat(0, 0.997607768f, 0, -0.0691284537f), EMotionType::Dynamic, 0);
    box.mFriction = box.mRestitution = box.mLinearDamping = box.mAngularDamping = 0;
    box.mLinearVelocity = Vec3(9.74253273f, 0, 5.62485409f);
    if(std::getenv("CCD")) box.mMotionQuality=EMotionQuality::LinearCast;
    if(!std::getenv("FREE")) box.mAllowedDOFs = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ;
    box.mAllowSleeping = false;
    BodyID id = bi.CreateAndAddBody(box, EActivation::Activate);
    double min_corner=0,end_low=0,finish_x=0,peak_i=0, peak = 0, height = 0, first=0,vx=0,vy=0,floorx=0;
    auto m=Mat44::sRotation(bi.GetRotation(id));
    float core=(a-.05f)*(std::abs(m.GetAxisX().GetX())+std::abs(m.GetAxisZ().GetX()));
    double startx=bi.GetPosition(id).GetX();
    for (hits.frame = 0; hits.frame <= 90; ++hits.frame) {
        for (int i=0; i<steps; ++i)
        {
            float oldx=bi.GetPosition(id).GetX();
            if (ps.Update(1.0f / (60*steps),1, &tmp, &jobs) != EPhysicsUpdateError::None) std::abort();
            if (1000.0*(double(bi.GetPosition(id).GetY())-b)>peak) peak_i=double(hits.frame)+double(i+1)/steps;
            peak = std::max(peak, 1000.0*(double(bi.GetPosition(id).GetY())-b));
            if (bi.GetLinearVelocity(id).GetY() > .001f && first==0) {
                vx=bi.GetLinearVelocity(id).GetX();vy=bi.GetLinearVelocity(id).GetY();
                first=oldx;floorx=bi.GetPosition(id).GetX();
            }
        }
        auto p = bi.GetPosition(id);
        Vec3 v = bi.GetLinearVelocity(id);
        auto rot=Mat44::sRotation(bi.GetRotation(id));
        finish_x=double(p.GetX());
        double span=.05f+(a-.05f)*(std::abs(rot.GetAxisX().GetY())+std::abs(rot.GetAxisZ().GetY()))+(b-.05f)*std::abs(rot.GetAxisY().GetY());
        end_low=1000*(double(p.GetY())-span);
        if(finish_x>.9) min_corner=std::min(min_corner,end_low-1000*double(rise));
        height = 1000.0 * (double(p.GetY()) - double(b));
        peak = std::max(height, peak);
        if (hits.frame == 32 && std::getenv("TRACE")) std::printf("finish32_mm %.6f\n", height);
        if (hits.frame >= 15 && hits.frame <= 21 && std::getenv("TRACE"))
            std::printf("frame %d x %.6f lift_mm %.6f vx %.6f vy %.6f vz %.6f\n", hits.frame, double(p.GetX()), height, double(v.GetX()), double(v.GetY()), double(v.GetZ()));
    }
    std::printf("%d\t%.9f\t%.9f\t%.9f\t%.9f\t%.9f\t%.9f\t%.9f\t%.9f\t%.9f\t%.9f\t%.9f\t%.9f\t%.9f\n",steps,1.e3*offset,startx,double(core),peak,height,first,floorx,vx,vy,end_low,min_corner,finish_x,peak_i);
}
int main(int argc, char **argv) {
    RegisterDefaultAllocator(); Factory::sInstance = new Factory; RegisterTypes();
    std::printf("substeps\toffset_mm\tstart_x\tcore_half_x\tpeak_mm\tfinal_mm\tx_before\tx_after\tvx_after\tvy_after\tend_low\tmin_corner\tfinish_x\tpeak_tick\n");
    int count=argc>1? std::atoi(argv[1]):1;
    int first=argc>2? std::atoi(argv[2]):0;
    int last=argc>3? std::atoi(argv[3]):(argc>2? first:63);
    for(int i=first; i<=last; ++i)
        Run(count,.001f*float(1000.0*9.74253273*(i-32)/(64*60)));
    UnregisterTypes(); delete Factory::sInstance; Factory::sInstance = nullptr;
}
