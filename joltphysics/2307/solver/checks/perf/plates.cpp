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
	unsigned validated = 0;
	ValidateResult OnContactValidate(const Body &, const Body &, RVec3Arg, const CollideShapeResult &) override
	{
		++validated;
		return ValidateResult::AcceptAllContactsForThisBodyPair;
	}
	std::atomic<long> added { 0 }, persisted { 0 }, removed { 0 }, points { 0 };
	void OnContactAdded(const Body &, const Body &, const ContactManifold &m, ContactSettings &) override { ++added; points += long(m.mRelativeContactPointsOn1.size()); }
	void OnContactPersisted(const Body &, const Body &, const ContactManifold &m, ContactSettings &) override { ++persisted; points += long(m.mRelativeContactPointsOn1.size()); }
	void OnContactRemoved(const SubShapeIDPair &) override { ++removed; }
};
int main()
{
	RegisterDefaultAllocator(); Factory::sInstance = new Factory; RegisterTypes();
	TempAllocatorMalloc ta; JobSystemSingleThreaded js(cMaxPhysicsJobs); BPL bpl; ObjectVsBroadPhaseLayerFilter of; ObjectLayerPairFilter pf;
	constexpr int axis = 1, budget = 64, steps = 800;
	constexpr float sign = 1.0f, high = 0.001f, start_v = 0.0f, radius = 0.0f;
	constexpr bool cache = true, reverse = false;
	for (bool observe : {false, true}) for (int tiles : {3, 11, 25})
	{
		Listener listener;
		PhysicsSystem ps; ps.Init(32, 0, 64, budget, bpl, of, pf);
		BodyInterface &bi = ps.GetBodyInterface(); if (observe) ps.SetContactListener(&listener);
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
				float h=k==(7*i+3)%tiles?high:high*float((k*17+i*19+23)%37)/37.0f;
				const float w=1.0f/tiles;
				cs.AddShape((x-1.0f+(2.0f*k+1.0f)*w)*side+(h-0.5f)*up,Quat::sIdentity(),new BoxShape(w*side+0.5f*up.Abs()+fwd,radius));
			}
			Vec3 point=x*side+(0.201f+high)*up;
			BodyCreationSettings s(new BoxShape(1.125f*(side+fwd)+0.2f*up.Abs(),radius), RVec3(point), Quat::sIdentity(), EMotionType::Dynamic,0);
			s.mAllowedDOFs=axis==0?EAllowedDOFs::TranslationX:axis==1?EAllowedDOFs::TranslationY:EAllowedDOFs::TranslationZ;
			s.mLinearVelocity=start_v*up;
			s.mAllowSleeping=false;
			plates[i]=bi.CreateAndAddBody(s,EActivation::Activate);
		}
		BodyCreationSettings base(cs.Create().Get(), RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, 0);
		bi.CreateAndAddBody(base,EActivation::DontActivate);
		for (int step=0;step<120;++step)
			if (ps.Update(1.0f/60, 1, &ta, &js) != EPhysicsUpdateError::None) std::abort();
		listener.validated=0;
		auto start = std::chrono::steady_clock::now();
		for (int step=0;step<steps;++step)
			if (ps.Update(1.0f/60, 1, &ta, &js) != EPhysicsUpdateError::None) std::abort();
		double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count() / steps;
		for (BodyID id: plates)
			if (std::abs(Vec3(bi.GetPosition(id)).Dot(up)-(0.2f+high)) > 1.0e-5f) std::abort();
		printf("%d %d %.5f %.3f\n", int(observe), tiles, us, double(listener.validated) / steps);
	}
	UnregisterTypes(); delete Factory::sInstance; Factory::sInstance=nullptr;
}
