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
static bool wrapped, sharp, reduce;
struct Hits final : ContactListener {
    int n=0;
    Vec3 normal=Vec3::sZero();
    float depth=-1.f;
    void OnContactAdded(const Body &b1,const Body &,const ContactManifold &m,ContactSettings &) override {
        ++n;
        normal=b1.IsDynamic()?m.mWorldSpaceNormal:-m.mWorldSpaceNormal;
        depth=m.mPenetrationDepth;
    }
};
// Half-metre half-width bodies with 50 mm corner radii. The moving body is initially unsupported.
static void Run(float overlap, float h, float vx, float vy, bool locked, float angle) {
    TempAllocatorMalloc tmp; JobSystemSingleThreaded jobs(cMaxPhysicsJobs);
    Layers layers; ObjectVsBroadPhaseLayerFilter filter; ObjectLayerPairFilter pairs; Hits hits;
    PhysicsSystem ps; ps.Init(8,0,64,64,layers,filter,pairs);
    ps.SetContactListener(&hits);
    auto settings = ps.GetPhysicsSettings();
    settings.mUseManifoldReduction = reduce;
    if(const char *p=std::getenv("SPEC")) settings.mSpeculativeContactDistance=std::atof(p);
    if(std::getenv("TIGHT")) { settings.mLinearCastThreshold=.01f; settings.mLinearCastMaxPenetration=.0001f; }
    ps.SetPhysicsSettings(settings);
    auto &bi=ps.GetBodyInterface();
    Quat q=Quat::sRotation(Vec3::sAxisZ(),DegreesToRadians(angle));
    const Vec3 gx=q.Conjugated()*ps.GetGravity();
    float radius = sharp ? 0.f : .05f;
    RefConst<Shape> floor = new BoxShape(Vec3(.5f,.5f,1),radius);
    if(wrapped){
        StaticCompoundShapeSettings tiles;
        tiles.AddShape(Vec3::sZero(),Quat::sIdentity(),floor);
        tiles.AddShape(Vec3(4,0,0),Quat::sIdentity(),floor);
        floor=tiles.Create().Get();
    }
    bi.CreateAndAddBody(BodyCreationSettings(floor,RVec3(q*Vec3(.5f,h-.5f,0)),q,EMotionType::Static,0),EActivation::DontActivate);
    BodyCreationSettings b(new BoxShape(Vec3(.5f,.5f,.5f),radius),RVec3(q*Vec3(-.5f+overlap,.5f,0)),q,EMotionType::Dynamic,0);
    if(std::getenv("TIGHT")) b.mMotionQuality=EMotionQuality::LinearCast;
    b.mLinearVelocity=q*Vec3(vx,vy,0);
    b.mLinearDamping=b.mAngularDamping=b.mFriction=b.mRestitution=0;
    if(locked)b.mAllowedDOFs=EAllowedDOFs::TranslationX|EAllowedDOFs::TranslationY|EAllowedDOFs::TranslationZ;
    b.mAllowSleeping=false;
    BodyID id=bi.CreateAndAddBody(b,EActivation::Activate);
    const float dt=1./60;
    int first=-1;
    float firstgap=-1.f;
    float worstgap=100.f;
    for(int i=0;i<15;++i) {
        auto p0=q.Conjugated()*Vec3(bi.GetPosition(id));
        auto v0=q.Conjugated()*bi.GetLinearVelocity(id);
        auto free=v0+gx*dt;
        auto gap=[h](Vec3 p){return std::hypot(std::max(0.f,-p.GetX()-.4f),std::max(0.f,p.GetY()-.4f-h))-.1f;};
        if(ps.Update(dt,1,&tmp,&jobs)!=EPhysicsUpdateError::None)std::abort();
        const auto v=q.Conjugated()*bi.GetLinearVelocity(id);
        float g=gap(q.Conjugated()*Vec3(bi.GetPosition(id)));
        if((v-free).Length()>1.e-4f && first<0){
            first=i;
            const Vec3 nearest0(-p0.GetX()-.4f,p0.GetY()-.4f-h,0);
            const Vec3 delta=Vec3(-free.GetX(),free.GetY(),0)*dt;
            firstgap=std::min(gap(p0),gap(p0+free*dt));
            for (float t:{delta.LengthSq()>0?Clamp(-nearest0.Dot(delta)/delta.LengthSq(),0.f,1.f):0.f,
                          delta.GetX()==0?0.f:Clamp(-nearest0.GetX()/delta.GetX(),0.f,1.f),
                          delta.GetY()==0?0.f:Clamp(-nearest0.GetY()/delta.GetY(),0.f,1.f)})
                firstgap=std::min(firstgap,gap(p0+free*(t*dt)));}
        worstgap=std::min(worstgap,g);
    }
    printf("%d %d %.4f %.4f %.3f %.3f %.2f %d %.4f %.4f\n",int(wrapped),int(reduce),1000.*overlap,1000.*h,double(vx),double(vy),double(angle),first,1000.*firstgap,1000.*worstgap);
}
int main(){
    RegisterDefaultAllocator(); Factory::sInstance=new Factory;RegisterTypes();
    puts("wrap reduce overlap_mm h_mm vx vy tilt first_step first_gap_mm worst_gap_mm");
    for(bool w:{false,true})
    for(bool r:{false,true}){
    wrapped=w;reduce=r;sharp=false;
    for(float angle:{0.f,10.f,-5.f})
    for(float h:{-.005f,0.f,.0005f,.005f})
    for(float over:{.03f,.035f,.04f,.045f,.05f,.055f,.06f})
    for(float vy:{0.f,-.1f,-.5f})
    for(float vx:{-.5f,0.f,.1f,.5f,1.f,2.f})Run(over,h,vx,vy,true,angle);
    }
    UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;
}
