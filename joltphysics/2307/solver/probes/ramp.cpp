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
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
// Move a sphere from a horizontal patch onto a two-degree ramp.
// Feed the three actual narrow-phase hits in each possible order.
struct Capture final:ContactListener {
    Vec3 normal=Vec3::sZero();
    int count=0;
    void OnContactAdded(const Body &,const Body &,const ContactManifold &m, ContactSettings &) override {
        normal=m.mWorldSpaceNormal; ++count;
    }
};
static float Run(const int *perm) {
    TempAllocatorMalloc tmp; JobSystemSingleThreaded jobs(cMaxPhysicsJobs);
    Layers layers; ObjectVsBroadPhaseLayerFilter filter; ObjectLayerPairFilter pairs; Capture capture;
    PhysicsSystem ps; ps.Init(8,0,64,64,layers,filter,pairs);
    ps.SetContactListener(&capture);
    const float a=DegreesToRadians(2.0f),c=Cos(a),s=Sin(a);
    auto &bi=ps.GetBodyInterface();
    StaticCompoundShapeSettings floor;
    floor.AddShape(Vec3(-.495f,-.1f,-.495f),Quat::sIdentity(),new BoxShape(Vec3(.505f,.1f,.505f),.005f));
    floor.AddShape(Vec3(-.495f,-.1f,.508f),Quat::sIdentity(),new BoxShape(Vec3(.505f,.1f,.492f),.005f));
    float x=.51f;
    floor.AddShape(Vec3(x+.1f*s,x*s/c+.5f-.5f/c-.1f*c,0),Quat::sRotation(Vec3::sAxisZ(),a),new BoxShape(Vec3(.495f,.1f,1),.001f));
    bi.CreateAndAddBody(BodyCreationSettings(floor.Create().Get(),RVec3::sZero(),Quat::sIdentity(),EMotionType::Static,0),EActivation::DontActivate);
    BodyCreationSettings cfg(new SphereShape(.5f),RVec3(0,.5f,0),Quat::sIdentity(),EMotionType::Dynamic,0);
    cfg.mFriction=cfg.mRestitution=cfg.mLinearDamping=cfg.mAngularDamping=0;
    cfg.mLinearVelocity=Vec3(5,0,0);
    BodyID id=bi.CreateAndAddBody(cfg,EActivation::Activate);
    ps.SetSimCollideBodyVsBody([&](const Body &b1,const Body &b2,Mat44Arg t1,Mat44Arg t2,CollideShapeSettings &settings,CollideShapeCollector &col,const ShapeFilter &filter2) {
        AllHitCollisionCollector<CollideShapeCollector> all;
        PhysicsSystem::sDefaultSimCollideBodyVsBody(b1,b2,t1,t2,settings,all,filter2);
        if(all.mHits.size()!=3){std::fprintf(stderr,"got %u hits\n",unsigned(all.mHits.size()));std::exit(4);}
        const CollideShapeResult *p[3]={};
        for (const auto &hit:all.mHits) {
            Vec3 n=hit.mPenetrationAxis.Normalized();
            int i=n.GetX()>.01f?2:n.GetZ()>.01f?1:0;
            if (perm[0]==0 && perm[1]==1)
                std::printf("hit %d n %.7f %.7f %.7f depth_mm %.7f\n",i,double(n.GetX()),double(n.GetY()),double(n.GetZ()),1000.*hit.mPenetrationDepth);
            if(p[i]) std::exit(5);
            p[i]=&hit;
        }
        for(int i=0;i<3;++i) col.AddHit(*p[perm[i]]);
    });
    if(ps.Update(1.f/60,1,&tmp,&jobs)!=EPhysicsUpdateError::None||capture.count!=1)std::exit(6);
    Vec3 v=bi.GetLinearVelocity(id);
    std::printf("order %d%d%d nx %.8f nz %.8f vx %.8f vy %.8f vz %.8f\n",perm[0],perm[1],perm[2],double(capture.normal.GetX()),double(capture.normal.GetZ()),double(v.GetX()),double(v.GetY()),double(v.GetZ()));
    return v.GetY();
}
int main() {
    RegisterDefaultAllocator(); Factory::sInstance=new Factory; RegisterTypes();
    int perm[3]={0,1,2};
    float min_vy=1.e6f,max_vy=-1.e6f;
    do {float vy=Run(perm);min_vy=std::min(min_vy,vy);max_vy=std::max(max_vy,vy);}while(std::next_permutation(perm,perm+3));
    UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;
    return min_vy<=0||max_vy-min_vy>1.e-5f?1:0;
}
