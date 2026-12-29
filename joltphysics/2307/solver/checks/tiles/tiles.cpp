// tiles <count> <seed> <steps>
// WMAX=<m> limits the half width of the tiles, EDGE=1 switches on enhanced internal edge removal, SPEED=<m/s>, STEP=<mm> raises every second tile, SEPARATE=1 makes every tile its own body.
// CHECK=1: before every step, compare the contact of the body with every tile with the exact distance and print the ones that are more than 0.1 mm off.
// Two more columns at the end: deepest penetration that a contact reported, height at the end.
// More switches: GRAV=<factor> scales gravity (0 = none), PLATFORM="vx vy vz" makes the floor a kinematic body that moves with this velocity (the body gets it too),
// DYNTILES=1 makes every tile a heavy dynamic body without gravity (TILEMASS=<kg>, default 1e7; the weight of the body pushes a tile down a little), FIRST=1 creates the sliding body before the floor (other order of the body ids),
// SENSOR=1 adds a sensor box on the path. The last line then gives the number of sensor callbacks.
// Tile rows are index, shape, convex radius, half-width Z, first step with no contact (-1 if none), Y deviation at that step, largest signed height deviation by magnitude, lateral velocity error, tilt.
// rest <count> <seed> <steps> : bodies that rest on or slide without friction over a flat floor (one long box, tiles, a mesh, a hull) in a full simulation, any yaw, floor size, convex radius 0 or 5 cm.
// The exact answer is simple: height, direction of travel and orientation stay as they are and the contact never goes away.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include "jref.h"
#include <random>
#include <thread>
#include <mutex>
#include <atomic>
#include <cstdio>
using namespace JPH;
struct BPL final:BroadPhaseLayerInterface{uint GetNumBroadPhaseLayers()const override{return 1;}BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer)const override{return BroadPhaseLayer(0);}
#if defined(JPH_EXTERNAL_PROFILE)||defined(JPH_PROFILE_ENABLED)
 const char*GetBroadPhaseLayerName(BroadPhaseLayer)const override{return "l";}
#endif
};
static bool gT=getenv("TRACE")!=nullptr;static std::atomic<long>gSensor{0};struct Lis:ContactListener{int n=0;float pen=0;void p(const char*w,const Body&a,const ContactManifold&m){if(a.IsSensor()){++gSensor;return;}++n;pen=std::max(pen,m.mPenetrationDepth);if(gT){printf("   %s sub %x normal %.6f %.6f %.6f depth %.6g points %u\n",w,m.mSubShapeID1.GetValue(),m.mWorldSpaceNormal.GetX(),m.mWorldSpaceNormal.GetY(),m.mWorldSpaceNormal.GetZ(),m.mPenetrationDepth,uint(m.mRelativeContactPointsOn1.size()));for(Vec3 q:m.mRelativeContactPointsOn2)printf("      point %.5f %.5f %.5f\n",q.GetX(),q.GetY(),q.GetZ());}}void OnContactAdded(const Body&a,const Body&b,const ContactManifold&m,ContactSettings&)override{p("new",b.IsSensor()?b:a,m);}void OnContactPersisted(const Body&a,const Body&b,const ContactManifold&m,ContactSettings&)override{p("old",b.IsSensor()?b:a,m);}};
static const char*kF[]={"long box","tiles","mesh","hull","tilted box"},*kS[]={"box","capsule lying","cylinder","sphere","hull"};
struct R{long n=0,sunk=0,high=0,turn=0,spin=0,lost=0;double wh=0,wt=0,ws=0;};
int main(int c,char**v){RegisterDefaultAllocator();Factory::sInstance=new Factory;RegisterTypes();long N=atol(v[1]);uint64_t seed=strtoull(v[2],0,0);int steps=atoi(v[3]);R tot[5][5][2];std::mutex mu;std::atomic<long>nx{0};
 auto work=[&]{TempAllocatorMalloc ta;JobSystemSingleThreaded js(cMaxPhysicsJobs);BPL bpl;ObjectVsBroadPhaseLayerFilter of;ObjectLayerPairFilter pf;for(;;){long i=nx++;if(i>=N)break;static long only=getenv("ONLY")?atol(getenv("ONLY")):-1;if(only>=0&&i!=only)continue;std::mt19937_64 g(seed*1000003+i);std::uniform_real_distribution<float>U(0,1);auto pm=[&]{return 2*U(g)-1;};
   int f=int(i%5),s=int(i/5%5),slide=int(i/25%2);if(f!=1||!slide)continue;float cr=U(g)<0.5f?0.0f:0.05f;float L=std::pow(10.0f,1.5f+1.8f*U(g)),W=U(g)<0.5f?L:1+3*U(g);if(getenv("WMAX"))W=std::min(W,float(atof(getenv("WMAX"))));float yaw=U(g)<0.3f?DegreesToRadians(float(15*int(24*U(g)))):float(JPH_PI)*pm();Quat Q=Quat::sRotation(Vec3::sAxisY(),yaw);
   PhysicsSystem ps;ps.Init(64,0,256,256,bpl,of,pf);if(getenv("NO_SPEC")){PhysicsSettings options=ps.GetPhysicsSettings(); options.mSpeculativeContactDistance=0.0f; ps.SetPhysicsSettings(options);}Lis lis;ps.SetContactListener(&lis);BodyInterface&bi=ps.GetBodyInterface();
   RefConst<Shape>F;Vec3 up=Vec3::sAxisY();Quat FQ=Q;if(f==0||f==4)F=new BoxShape(Vec3(L,0.5f,W),cr);if(f==4){FQ=Quat(pm(),pm(),pm(),pm()).Normalized();up=FQ*Vec3::sAxisY();Q=FQ;}
   std::vector<Mat44>tileAt;RefConst<Shape>tileShape;std::vector<BodyCreationSettings>floors;static bool dyntiles=getenv("DYNTILES")!=nullptr;static float stepmm=getenv("STEP")?float(atof(getenv("STEP"))):0.0f;static bool separate=getenv("SEPARATE")!=nullptr||getenv("DYNTILES")!=nullptr;if(f==1){StaticCompoundShapeSettings cs;for(int k=-12;k<=12;++k){Ref<Shape>tile=new BoxShape(Vec3(1.5f,0.5f,W),getenv("FLAT_EDGE")?0.0f:cr);tileShape=tile;tileAt.push_back(Mat44::sRotationTranslation(FQ,Q*Vec3(3.0f*k,(k&1)?0.001f*stepmm:0.0f,0)));Vec3 at(3.0f*k,(k&1)?0.001f*stepmm:0.0f,0);if(separate)floors.push_back(BodyCreationSettings(tile,RVec3(Q*at),FQ,EMotionType::Static,0));else cs.AddShape(at,Quat::sIdentity(),tile);}if(!separate)F=cs.Create().Get();}
   if(f==2){TriangleList t;for(int a=-20;a<20;++a)for(int b=-4;b<4;++b){float x0=1.7f*a,z0=1.7f*b,x1=1.7f*(a+1),z1=1.7f*(b+1);Float3 p(x0,0.5f,z0),q(x0,0.5f,z1),r(x1,0.5f,z1),o(x1,0.5f,z0);t.push_back(Triangle(p,q,r));t.push_back(Triangle(p,r,o));}F=MeshShapeSettings(t).Create().Get();}
   if(f==3){Array<Vec3>p;for(int a=0;a<8;++a)p.push_back(Vec3(a&1?L:-L,a&2?0.5f:-0.5f,a&4?W:-W));F=ConvexHullShapeSettings(p,cr).Create().Get();}
   RefConst<Shape>B;float h=0;Quat sq=Quat::sIdentity();float a=0.2f+0.5f*U(g),b=0.2f+0.4f*U(g),d=0.2f+0.5f*U(g);
   if(s==0){B=new BoxShape(Vec3(a,b,d),cr);h=b;}if(s==1){B=new CapsuleShape(a,b);h=b;sq=Quat::sRotation(Vec3::sAxisX(),0.5f*JPH_PI);}if(s==2){B=new CylinderShape(b,a,cr);h=b;}if(s==3){B=new SphereShape(b);h=b;}
   if(s==4){Array<Vec3>p;for(int k=0;k<12;++k)p.push_back(Vec3(a*Cos(k*JPH_PI/3),k<6?-b:b,a*Sin(k*JPH_PI/3)));B=ConvexHullShapeSettings(p,cr).Create().Get();h=b;}
   if(F!=nullptr)floors.push_back(BodyCreationSettings(F,RVec3::sZero(),FQ,EMotionType::Static,0));
   float by=float(JPH_PI)*pm();Vec3 st=Q*Vec3(slide?-8.0f:0.3f*pm(),0,W>1.9f?0.4f*pm():0);static float speed=getenv("SPEED")?float(atof(getenv("SPEED"))):3.0f;Vec3 vel=slide?Q*Vec3(speed,0,0):Vec3::sZero();BodyCreationSettings bs(B,RVec3(st+up*(0.5f+h)),Q*Quat::sRotation(Vec3::sAxisY(),by)*sq,EMotionType::Dynamic,0);bs.mFriction=0;bs.mRestitution=0;bs.mLinearDamping=bs.mAngularDamping=0;bs.mLinearVelocity=vel;bs.mAllowSleeping=false;if(getenv("EDGE"))bs.mEnhancedInternalEdgeRemoval=true;
   static float grav=getenv("GRAV")?float(atof(getenv("GRAV"))):1.0f;ps.SetGravity(-9.81f*grav*up);Vec3 plat=Vec3::sZero();if(getenv("PLATFORM")){float a=0,b=0,c=0;sscanf(getenv("PLATFORM"),"%f %f %f",&a,&b,&c);plat=Q*Vec3(a,b,c);}bs.mLinearVelocity=vel+plat;
   std::vector<BodyID>fid;auto addFloors=[&]{for(BodyCreationSettings&fs:floors){EActivation act=EActivation::DontActivate;if(getenv("PLATFORM")){fs.mMotionType=EMotionType::Kinematic;fs.mLinearVelocity=plat;fs.mAllowSleeping=false;act=EActivation::Activate;}
     if(dyntiles){fs.mMotionType=EMotionType::Dynamic;fs.mGravityFactor=0;fs.mAllowSleeping=false;fs.mFriction=0;fs.mOverrideMassProperties=EOverrideMassProperties::CalculateInertia;fs.mMassPropertiesOverride.mMass=getenv("TILEMASS")?float(atof(getenv("TILEMASS"))):1.0e7f;act=EActivation::Activate;}fid.push_back(bi.CreateAndAddBody(fs,act));}
     if(getenv("SENSOR")){BodyCreationSettings ss(new BoxShape(Vec3(1.0f,0.5f,2.0f)),RVec3(Q*Vec3(0,1.0f,0)),FQ,EMotionType::Static,0);ss.mIsSensor=true;bi.CreateAndAddBody(ss,EActivation::DontActivate);}};
   static bool sliderFirst=getenv("FIRST")!=nullptr;if(!sliderFirst)addFloors();BodyID id=bi.CreateAndAddBody(bs,EActivation::Activate);if(sliderFirst)addFloors();RVec3 floor0=fid.empty()?RVec3::sZero():bi.GetPosition(fid[0]);double wh=0,wt=0,ws=0;bool lost=false;int first=-1;double first_y=0;Vec3 up0=bi.GetRotation(id).Conjugated()*up;
   for(int k=0;k<steps;++k){lis.n=0;if(gT){Vec3 q=Vec3(bi.GetPosition(id));Quat o=bi.GetRotation(id);Vec3 w=bi.GetLinearVelocity(id);printf("step %d pos %.9g %.9g %.9g rot %.9g %.9g %.9g %.9g vel %.5g %.5g %.5g\n",k,q.GetX(),q.GetY(),q.GetZ(),o.GetX(),o.GetY(),o.GetZ(),o.GetW(),w.GetX(),w.GetY(),w.GetZ());}if(getenv("CHECK")&&s!=1&&s!=3){Mat44 bt=Mat44::sRotationTranslation(bi.GetRotation(id),Vec3(bi.GetPosition(id)));for(size_t ti=0;ti<tileAt.size();++ti){if((Vec3(bi.GetPosition(id))-tileAt[ti].GetTranslation()).Length()>W+4)continue;
      ref::Cert rc=JDepth(B,bt,tileShape,tileAt[ti],1e-7);CollideShapeSettings cs;cs.mMaxSeparationDistance=0.02f;ClosestHitCollisionCollector<CollideShapeCollector>col;Mat44 t2=tileAt[ti];t2.SetTranslation(t2.GetTranslation()-bt.GetTranslation());Mat44 t1=bt;t1.SetTranslation(Vec3::sZero());CollisionDispatch::sCollideShapeVsShape(B,tileShape,Vec3::sOne(),Vec3::sOne(),t1,t2,SubShapeIDCreator(),SubShapeIDCreator(),cs,col);
      double exact=rc.hi;bool want=exact>-0.02+1e-4,may=exact>-0.02-1e-4;double got=col.HadHit()?double(col.mHit.mPenetrationDepth):-9;Vec3 ax=col.HadHit()?col.mHit.mPenetrationAxis.Normalized():Vec3::sZero();double dev=col.HadHit()?ACos(std::clamp(float(ax.GetX()*rc.n.x+ax.GetY()*rc.n.y+ax.GetZ()*rc.n.z),-1.f,1.f)):0;
      if((col.HadHit()&&(!may||std::abs(got-exact)>1e-4||(dev>0.02&&exact<-1e-4)))||(!col.HadHit()&&want)){std::lock_guard<std::mutex>l(mu);printf("check i %ld step %d tile %zu: exact depth %.6f (proven above %.4f) direction %.4f %.4f %.4f | Jolt %s depth %.6f direction %.4f %.4f %.4f (%.2f deg off)\n",i,k,ti,exact,rc.lo,rc.n.x,rc.n.y,rc.n.z,col.HadHit()?"hit":"NO HIT",got,ax.GetX(),ax.GetY(),ax.GetZ(),dev*57.3);}}}
     if(ps.Update(1.0f/60,1,&ta,&js)!=EPhysicsUpdateError::None)std::abort();Vec3 p=Vec3(bi.GetPosition(id))-(fid.empty()?Vec3::sZero():Vec3(bi.GetPosition(fid[0])-floor0));double y=double(p.Dot(up))-0.5-h;if(std::abs(y)>std::abs(wh))wh=y;Vec3 vv=bi.GetLinearVelocity(id)-plat;vv-=up*vv.Dot(up);wt=std::max(wt,double((vv-vel).Length()));if(s!=1&&s!=3)ws=std::max(ws,double(ACos(min(1.0f,(bi.GetRotation(id)*up0).Dot(up)))));if(lis.n==0&&k>2&&!lost){lost=true;first=k;first_y=y;}}
   std::lock_guard<std::mutex>l(mu);printf("tile %ld %d %.9g %.9g %d %.9g %.9g %.9g %.9g %.9g %.9g\n",i,s,cr,W,first,first_y,wh,wt,ws,double(lis.pen),double(Vec3(bi.GetPosition(id)).Dot(up))-0.5-h);R&r=tot[f][s][slide];++r.n;if(wh<-0.025)++r.sunk;if(wh>0.005)++r.high;if(wt>0.03){++r.turn;}if(ws>0.01)++r.spin;if(lost)++r.lost;if(std::abs(wh)>std::abs(r.wh))r.wh=wh;r.wt=std::max(r.wt,wt);r.ws=std::max(r.ws,ws);if(getenv("SHOW")&&(wh<-0.025||wh>0.005||wt>0.03||ws>0.01||lost))printf("i %ld %s on %s slide %d cr %g L %g W %g yaw %.9g: height %.4g speed change %.3g tilt %.3g lost %d\n",i,kS[s],kF[f],slide,cr,L,W,yaw,wh,wt,ws,lost);}};
 std::vector<std::thread>th;int nt=getenv("NT")?atoi(getenv("NT")):8;for(int i=0;i<nt;++i)th.emplace_back(work);for(auto&x:th)x.join();
 R z;for(int f=0;f<5;++f)for(int m=0;m<2;++m){R r;for(int s=0;s<5;++s){R&q=tot[f][s][m];r.n+=q.n;r.sunk+=q.sunk;r.high+=q.high;r.turn+=q.turn;r.spin+=q.spin;r.lost+=q.lost;if(std::abs(q.wh)>std::abs(r.wh))r.wh=q.wh;r.wt=std::max(r.wt,q.wt);r.ws=std::max(r.ws,q.ws);}printf("%-10s %-7s n %5ld | sunk >2.5 cm %4ld lifted >5 mm %4ld (worst %7.4f m) | speed or direction changed >1%% %4ld (worst %.3g m/s) | tilted >0.6 deg %4ld (worst %.3g rad) | step without contact %4ld\n",kF[f],m?"sliding":"resting",r.n,r.sunk,r.high,r.wh,r.turn,r.wt,r.spin,r.ws,r.lost);if(getenv("SENSOR"))printf("sensor callbacks %ld\n",gSensor.load());}}
