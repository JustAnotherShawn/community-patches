#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <random>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <chrono>
#include <atomic>
using namespace JPH;
struct BPL final : BroadPhaseLayerInterface { uint GetNumBroadPhaseLayers() const override { return 1; } BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer) const override { return BroadPhaseLayer(0); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
	const char *GetBroadPhaseLayerName(BroadPhaseLayer) const override { return "l"; }
#endif
};
struct Listener final : ContactListener
{
	std::atomic<long> added { 0 }, persisted { 0 }, removed { 0 }, points { 0 };
	void OnContactAdded(const Body &, const Body &, const ContactManifold &m, ContactSettings &) override { ++added; points += long(m.mRelativeContactPointsOn1.size()); }
	void OnContactPersisted(const Body &, const Body &, const ContactManifold &m, ContactSettings &) override { ++persisted; points += long(m.mRelativeContactPointsOn1.size()); }
	void OnContactRemoved(const SubShapeIDPair &) override { ++removed; }
};
int main()
{
	RegisterDefaultAllocator(); Factory::sInstance = new Factory; RegisterTypes();
	TempAllocatorMalloc ta; JobSystemSingleThreaded js(cMaxPhysicsJobs); BPL bpl; ObjectVsBroadPhaseLayerFilter of; ObjectLayerPairFilter pf;
	printf("axis sign reverse cache budget tiles high_mm start_v plate_radius flags max_contacts min_contacts err_mm_per_s max_speed_m_s\n");
	for (int axis : {0,1,2}) for (float sign : {-1.0f,1.0f}) for (bool reverse : {false,true}) for (bool cache : {false, true})
	for (int budget : {32}) for (int tiles : {1,2,5})
	for (float high : {0.0005f,0.005f,0.018f}) for (float start_v : {-2.0f, -4.5f})
	for (float radius : {0.0f, 0.025f})
	{
		Listener listener;
		PhysicsSystem ps; ps.Init(32, 0, 64, budget, bpl, of, pf);
		BodyInterface &bi = ps.GetBodyInterface(); ps.SetContactListener(&listener);
		PhysicsSettings config; config.mUseBodyPairContactCache = cache; ps.SetPhysicsSettings(config);
		const Vec3 axes[3]={Vec3::sAxisX(),Vec3::sAxisY(),Vec3::sAxisZ()};
		Vec3 up = axes[axis] * sign, side=axes[(axis+1)%3], fwd=axes[(axis+2)%3];
		ps.SetGravity(-9.81f*up);
		StaticCompoundShapeSettings cs;
		BodyID plates[8];
		for (int i = 0; i < 8; ++i)
		{
			const float x=3.0f*i;
			for (int j=0;j<tiles;++j)
			{
				const int k=reverse?tiles-1-j:j;
				float h=k==tiles/2?high:0.0f;
				const float w=1.0f/tiles;
				cs.AddShape((x-1.0f+(2.0f*k+1.0f)*w)*side+(h-0.5f)*up,Quat::sIdentity(),new BoxShape(w*side+0.5f*up.Abs()+fwd,radius));
			}
			Vec3 point=x*side+(0.201f+high)*up;
			BodyCreationSettings s(new BoxShape(0.75f*(side+fwd)+0.2f*up.Abs(),radius), RVec3(point), Quat::sIdentity(), EMotionType::Dynamic,0);
			s.mAllowedDOFs=axis==0?EAllowedDOFs::TranslationX:axis==1?EAllowedDOFs::TranslationY:EAllowedDOFs::TranslationZ;
			s.mLinearVelocity=start_v*up;
			s.mAllowSleeping=false; s.mRestitution=0.6f; s.mLinearDamping=0.0f;
			plates[i]=bi.CreateAndAddBody(s,EActivation::Activate);
		}
		BodyCreationSettings base(cs.Create().Get(), RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, 0);
		bi.CreateAndAddBody(base,EActivation::DontActivate);
		unsigned flags=0; long mx=0,mn=1000;float err=0,jitter=0;
		for (int step=0;step<1;++step)
		{
			const long before=listener.added+listener.persisted;
			flags|=unsigned(ps.Update(1.0f/60,1,&ta,&js));
			const long n=listener.added+listener.persisted-before;
			mx=std::max(mx,n);mn=std::min(mn,n);
			if (step ==0)
				for (BodyID id: plates)
				{
					err=std::max(err,std::abs(bi.GetLinearVelocity(id).Dot(up)+0.6f*start_v));
					jitter=std::max(jitter,bi.GetLinearVelocity(id).Length());
				}
		}
		printf("%d %.0f %d %d %d %d %.3f %.2f %.3f %u %ld %ld %.6f %.9f\n",axis,double(sign),int(reverse),int(cache),budget,tiles,1000.0*high,double(start_v),double(radius),flags,mx,mn,1000.0*err,double(jitter));
	}
	UnregisterTypes(); delete Factory::sInstance; Factory::sInstance=nullptr;
}
