// spin : a rounded box moves straight onto a parallel rounded edge of a static box (or of one box in a compound). Everything is symmetric in z, so the
// impact must not turn the body about y (yaw) or x (roll). One contact point somewhere along the two parallel edges would do that.
// Printed: per case the largest yaw / roll speed after the impact (rad/s), and the sideways (z) speed.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <algorithm>
using namespace JPH;
struct BPL final : BroadPhaseLayerInterface { uint GetNumBroadPhaseLayers() const override { return 1; } BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer) const override { return BroadPhaseLayer(0); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
	const char *GetBroadPhaseLayerName(BroadPhaseLayer) const override { return "l"; }
#endif
};
int main()
{
	RegisterDefaultAllocator(); Factory::sInstance = new Factory; RegisterTypes(); TempAllocatorMalloc ta; JobSystemSingleThreaded js(cMaxPhysicsJobs); BPL bpl; ObjectVsBroadPhaseLayerFilter of; ObjectLayerPairFilter pf;
	const bool show = getenv("SHOW") != nullptr;
	for (int compound = 0; compound < 2; ++compound) for (int reduce = 0; reduce < 2; ++reduce) for (int grav = 0; grav < 2; ++grav)
	{
		int n = 0, hits = 0, turned = 0; float worst = 0, worst_z = 0;
		for (float overlap : { 0.002f, 0.01f, 0.03f, 0.045f }) for (float speed : { 0.5f, 1.0f, 3.0f, 6.0f }) for (int down = 0; down < 2; ++down) for (int phase = 0; phase < 6; ++phase)
		{
			PhysicsSystem ps; ps.Init(8, 0, 32, 32, bpl, of, pf); BodyInterface &bi = ps.GetBodyInterface(); if (!grav) ps.SetGravity(Vec3::sZero());
			PhysicsSettings st = ps.GetPhysicsSettings(); st.mUseManifoldReduction = reduce != 0; ps.SetPhysicsSettings(st);
			Ref<Shape> block = new BoxShape(Vec3(0.5f, 0.5f, 1.0f), 0.05f); Ref<Shape> floor = block;
			if (compound) { StaticCompoundShapeSettings cs; cs.AddShape(Vec3::sZero(), Quat::sIdentity(), block); cs.AddShape(Vec3(20, 0, 0), Quat::sIdentity(), block); floor = cs.Create().Get(); }
			bi.CreateAndAddBody(BodyCreationSettings(floor, RVec3::sZero() + (compound ? Vec3(floor->GetCenterOfMass()) * 0.0f : Vec3::sZero()), Quat::sIdentity(), EMotionType::Static, 0), EActivation::DontActivate);
			// moving: a bar of 0.6 x 0.4 x 1.2 m; its lower front edge overlaps the upper rim (overlap in height), or falling: its lower edge overlaps the rim sideways
			float lead = 0.03f + speed / 60.0f * (0.5f + float(phase) / 6.0f);
			Vec3 pos = down ? Vec3(-0.5f - 0.3f + overlap, 0.5f + 0.2f + lead, 0) : Vec3(-0.5f - 0.3f - lead, 0.5f + 0.2f - overlap, 0);
			BodyCreationSettings s(new BoxShape(Vec3(0.3f, 0.2f, 0.6f), 0.05f), RVec3(pos), Quat::sIdentity(), EMotionType::Dynamic, 0); s.mFriction = s.mRestitution = s.mLinearDamping = s.mAngularDamping = 0; s.mAllowSleeping = false; s.mLinearVelocity = down ? Vec3(0, -speed, 0) : Vec3(speed, 0, 0);
			BodyID id = bi.CreateAndAddBody(s, EActivation::Activate); float w = 0, vz = 0; bool hit = false;
			for (int k = 0; k < 12; ++k) { Vec3 v0 = bi.GetLinearVelocity(id); ps.Update(1.0f / 60, 1, &ta, &js); Vec3 dv = bi.GetLinearVelocity(id) - v0 - (grav ? Vec3(0, -9.81f / 60, 0) : Vec3::sZero()); hit |= dv.Length() > 0.01f; Vec3 av = bi.GetAngularVelocity(id); w = std::max(w, std::max(std::abs(av.GetX()), std::abs(av.GetY()))); vz = std::max(vz, std::abs(bi.GetLinearVelocity(id).GetZ())); }
			++n; hits += hit; if (w > 0.01f) { ++turned; if (show) printf("  %s overlap %g speed %g phase %d: yaw/roll %.3f rad/s\n", down ? "falling" : "sliding", (double)overlap, (double)speed, phase, (double)w); } worst = std::max(worst, w); worst_z = std::max(worst_z, vz);
		}
		printf("%-12s reduction %-3s gravity %-3s: %d cases, %d hit, %d turned, worst %.3f rad/s, sideways %.4f m/s\n", compound ? "compound" : "single box", reduce ? "on" : "off", grav ? "on" : "off", n, hits, turned, (double)worst, (double)worst_z);
	}
}
