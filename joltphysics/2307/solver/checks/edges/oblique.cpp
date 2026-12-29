// Send a short or long box diagonally past a rounded edge, changing the separating axis.
// We set a known support gap and velocity. No force can act if the gap stays positive.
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
#include <cmath>
#include <algorithm>
using namespace JPH;
struct BPL final : BroadPhaseLayerInterface {
    uint GetNumBroadPhaseLayers() const override { return 1; }
    BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer) const override { return BroadPhaseLayer(0); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char *GetBroadPhaseLayerName(BroadPhaseLayer) const override { return "default"; }
#endif
};
struct Measure final : ContactListener {
    int n = 0;
    Vec3 chosen=Vec3::sZero();
    float reported=0, lo=1, hi=-1;
    void OnContactAdded(const Body &b,const Body &,const ContactManifold &m,ContactSettings &) override {
        reported = -m.mPenetrationDepth;
        chosen = b.IsDynamic()? m.mWorldSpaceNormal : -m.mWorldSpaceNormal;
        n = int(m.mRelativeContactPointsOn1.size());
        for (int i=0; i<n; ++i) {
            float gap = (m.mRelativeContactPointsOn2[i] - m.mRelativeContactPointsOn1[i]).Dot(m.mWorldSpaceNormal);
            lo=std::min(lo,gap); hi=std::max(hi,gap);
        }
    }
};
int main() {
    RegisterDefaultAllocator(); Factory::sInstance=new Factory; RegisterTypes();
    TempAllocatorMalloc ta; JobSystemSingleThreaded js(cMaxPhysicsJobs); BPL bpl; ObjectVsBroadPhaseLayerFilter of; ObjectLayerPairFilter pf;
    puts("reduce\tcompound\tscene_rad\ttilt_rad\tside_rad\tradius_mm\tgap_mm\ttravel_mm\thalflength_mm\tside_travel_mm\tlower_bound_mm\tchosen_vs_n\tchosen_vs_alt\tpoints\treport_mm\tmin_gap_mm\tmax_gap_mm\tdelta_v\tturn");
    for (int reduce : {0,1}) for(int compound : {0,1})
    for (float rot : {0.f,0.73f})
    for (float angle : {0.f,0.0003f,0.002f,0.008f,0.015f,0.030f,0.05f,0.1f,0.2f,0.28f,0.30f})
    for (float side : {0.f})
    for (float r : {0.05f,0.001f})
    for (float half : {0.08f,0.15f,0.6f})
    for (float gap : {0.0005f,0.002f,0.005f,0.015f})
    for (float baseSlide : {-0.03f,-0.015f,0.015f,0.03f})
    for (float fraction : {1.05f,1.5f}) {
        const float slide = r > 0.01f ? baseSlide : 0.00095f * (baseSlide / 0.03f);
        Measure meter;
        PhysicsSystem ps; ps.Init(8,0,32,32,bpl,of,pf); ps.SetGravity(Vec3::sZero()); ps.SetContactListener(&meter);
        auto st = ps.GetPhysicsSettings(); st.mUseManifoldReduction = reduce != 0; ps.SetPhysicsSettings(st);
        auto &bi = ps.GetBodyInterface();
        Quat frame = Quat::sRotation(Vec3(1,2,3).Normalized(),rot);
        RefConst<Shape> floor = new BoxShape(Vec3(0.5f,0.5f,1.f),r);
        if(compound) {
            StaticCompoundShapeSettings cs;
            for(float dx : {0.f,4.f}) cs.AddShape(Vec3(dx,0,0),Quat::sIdentity(),floor);
            floor=cs.Create().Get();
        }
        bi.CreateAndAddBody(BodyCreationSettings(floor,RVec3::sZero(),frame,EMotionType::Static,0),EActivation::DontActivate);
        Vec3 n = Vec3(1,-1,0).Normalized();
        Quat tilt = Quat::sRotation(n,side) * Quat::sRotation(Vec3(1,1,0).Normalized(),angle);
        // n is the common support direction. In moving-box space it has signs (+,-,+) for angle > 0.
        // The extreme core point is a vertex, the stationary support is an edge with matching z.
        Vec3 corner = tilt * Vec3(0.3f-r,-0.2f+r,half-r);
        Vec3 center = Vec3(-0.5f+r,0.5f-r,corner.GetZ()) - (2*r+gap)*n - corner;
        BodyCreationSettings s(new BoxShape(Vec3(0.3f,0.2f,half),r),RVec3(frame*center),frame*tilt,EMotionType::Dynamic,0);
        s.mFriction=s.mRestitution=s.mLinearDamping=s.mAngularDamping=0;
        // Certify a free path using the projection of both rounded boxes on a fixed axis at both ends.
        Vec3 delta = n * (fraction*gap) + Vec3(1,1,0).Normalized()*slide;
        Vec3 line = (2*r + gap)*n;
        Vec3 alt = (line - Clamp(delta.Dot(line)/delta.LengthSq(),0.f,1.f)*delta).Normalized();
        float lower = -center.Dot(alt) - std::max(0.f,delta.Dot(alt))
            - (tilt.Conjugated()*alt).Abs().Dot(Vec3(0.3f-r,0.2f-r,half-r)) - r
            - alt.Abs().Dot(Vec3(0.5f-r,0.5f-r,1.f-r)) - r;
        s.mLinearVelocity = frame * (60*delta);
        BodyID id=bi.CreateAndAddBody(s,EActivation::Activate);
        if(ps.Update(1.f/60,1,&ta,&js)!=EPhysicsUpdateError::None) std::abort();
        Vec3 av=frame.Conjugated()*bi.GetAngularVelocity(id);
        printf("%d\t%d\t%.6g\t%.6g\t%.6g\t%.6g\t%.6g\t%.6g\t%.6g\t%.6g\t%.6g\t%.6g\t%.6g\t%d\t%.7g\t%.7g\t%.7g\t%.8g\t%.8g\n", reduce,compound,rot,angle,side,r*1000,gap*1000,fraction*gap*1000,half*1000,slide*1000,lower*1000,(meter.chosen-frame*n).Length(),(meter.chosen-frame*alt).Length(),meter.n,1000*meter.reported,1000*meter.lo,1000*meter.hi,(bi.GetLinearVelocity(id)-s.mLinearVelocity).Length(),std::hypot(av.GetX(),av.GetY()));
    }
    UnregisterTypes(); delete Factory::sInstance; Factory::sInstance=nullptr;
}
