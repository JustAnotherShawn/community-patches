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
    Vec3 freeVelocity=Vec3(vx,vy,0)+gx*dt;
    const Vec3 nearest0=Vec3(2*radius-overlap,2*radius-h,0);
    const Vec3 delta=Vec3(-freeVelocity.GetX(),freeVelocity.GetY(),0)*dt;
    // A straight translation of the two inner rectangles. Include the unconstrained
    // closest approach, both ends, and instants where the closest feature changes.
    float separation=1.e9f;
    for (float t:{0.f,1.f,Clamp(-nearest0.Dot(delta)/delta.LengthSq(),0.f,1.f),
                   delta.GetX()==0?0.f:Clamp(-nearest0.GetX()/delta.GetX(),0.f,1.f),
                   delta.GetY()==0?0.f:Clamp(-nearest0.GetY()/delta.GetY(),0.f,1.f)}) {
        const Vec3 p=Vec3::sMax(nearest0+t*delta,Vec3::sZero());
        separation=std::min(separation,p.Length()-2*radius);
    }
    if(ps.Update(dt,1,&tmp,&jobs)!=EPhysicsUpdateError::None)std::abort();
    const Vec3 v=q.Conjugated()*bi.GetLinearVelocity(id);
    const Vec3 n=q.Conjugated()*hits.normal;
    printf("%d %d %d ",int(wrapped),int(reduce),int(sharp));
    printf("%.4f %.4f %.3f %.3f %d %.2f %.5f %d %.6f %.6f %.6f %.6f %.6f %.6f %.6f %.6f\n",1000.*overlap,1000.*h,double(vx),double(vy),int(locked),double(angle),1000.*separation,hits.n,1000.*hits.depth,double(n.GetX()),double(n.GetY()),double(freeVelocity.GetX()),double(freeVelocity.GetY()),double(v.GetX()),double(v.GetY()),double((v-freeVelocity).Length()));
}
int main(){
    RegisterDefaultAllocator(); Factory::sInstance=new Factory;RegisterTypes();
    puts("wrap reduce sharp overlap_mm h_mm vx vy locked tilt min_gap_mm n depth_mm nx ny free_vx free_vy actual_vx actual_vy delta");
    for(bool w:{false,true})
    for(bool r:{false,true}){
    wrapped=w;reduce=r;sharp=false;
    for(float angle:{0.f,10.f,-5.f})
    for(bool locked:{false,true})
    for(float h:{-.005f,0.f,.0005f,.0015f,.003f,.005f,.010f,.015f})
    for(float over:{.035f,.040f,.045f,.050f,.055f,.060f,.065f,.070f,.075f,.080f})
    for(float vy:{0.f,-.1f,-.5f})
    for(float vx:{-.5f,0.f,.1f,.5f,1.f,2.f})Run(over,h,vx,vy,locked,angle);
    sharp=true;
    for(float angle:{0.f,10.f,-5.f})
    for(float gap:{.001f,.005f,.010f,.015f,.019f})
    for(float width:{.003f,.010f,.1f,.25f,.5f})
    for(float speed:{.4f,1.f,1.5f,2.f}){
        Run(-gap,width,speed,0.f,true,angle);
        Run(width,-gap,0.f,-speed,true,angle);
    }
    }
    UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;
}
