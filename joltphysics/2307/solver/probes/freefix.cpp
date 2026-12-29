// Run a yawing platform, shallow stair and cylinder crossing flat seams twice.
// Compare a rotation lock with the same body free to rotate.
// Prints the peak above the expected level, the largest sink and the end height, in mm.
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
#include <cstdio>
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
	const EAllowedDOFs locked = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ;
	for (int test = 0; test < 4; ++test) for (int free = 0; free < 2; ++free)
	{
		PhysicsSystem ps; ps.Init(8, 0, 64, 64, bpl, of, pf); BodyInterface &bi = ps.GetBodyInterface(); StaticCompoundShapeSettings floor; BodyID platform; float level = 0, base = 0; int steps = 0; const char *name = "";
		BodyCreationSettings s;
		if (test < 2)
		{
			const bool raised = test == 1; const float rise = raised ? 0.0005f : 0.0f; name = raised ? "yawing platform, 0.5 mm step, box" : "yawing platform, flat, cylinder";
			floor.AddShape(Vec3(-2, 0, 0), Quat::sIdentity(), new BoxShape(Vec3(2, 0.5f, 4), 0.05f)); floor.AddShape(Vec3(2, rise, 0), Quat::sIdentity(), new BoxShape(Vec3(2, 0.5f, 4), 0.05f));
			BodyCreationSettings p(floor.Create().Get(), RVec3::sZero(), Quat::sIdentity(), EMotionType::Kinematic, 0); platform = bi.CreateAndAddBody(p, EActivation::Activate); bi.SetAngularVelocity(platform, Vec3(0, -0.35f, 0));
			float phase = raised ? 0.5625f : 0.25f; Ref<Shape> shape = raised ? Ref<Shape>(new BoxShape(Vec3::sReplicate(0.5f), 0.05f)) : Ref<Shape>(new CylinderShape(0.5f, 0.5f, 0.05f));
			s = BodyCreationSettings(shape, RVec3(-0.8f - 0.05f * phase, 1, 0.125f), Quat::sIdentity(), EMotionType::Dynamic, 0); s.mLinearVelocity = Vec3(3, 0, 0); base = 1.0f; level = rise; steps = 36;
		}
		else
		{
			const bool stair = test == 2; name = stair ? "stairs of 0.5 mm, cylinder" : "flat seams, cylinder";
			for (int i = 3; i >= 0; --i) { float x0 = i == 0 ? -6.0f : 0.5f * float(i - 1), x1 = i == 3 ? 7.0f : 0.5f * float(i); floor.AddShape(Vec3(0.5f * (x0 + x1), (stair ? 0.0005f * float(i) : 0.0f) - 0.5f, 0), Quat::sIdentity(), new BoxShape(Vec3(0.5f * (x1 - x0), 0.5f, 8.0f), 0.05f)); }
			bi.CreateAndAddBody(BodyCreationSettings(floor.Create().Get(), RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, 0), EActivation::DontActivate);
			if (stair) { const float h = 0.455446184f; s = BodyCreationSettings(new CylinderShape(h, 0.419484198f, 0.05f), RVec3(-1.73282385f, h, -1.00044632f), Quat(0, 0.963080943f, 0, -0.269212067f), EMotionType::Dynamic, 0); s.mLinearVelocity = Vec3(2.78637981f, 0, 1.6087172f); base = h; level = 0.0015f; steps = 96; }
			else { const float h = 0.561765611f; s = BodyCreationSettings(new CylinderShape(h, 0.320273191f, 0.05f), RVec3(-1.49883258f, h, -0.865351439f), Quat(0, 0.939777970f, 0, -0.341785520f), EMotionType::Dynamic, 0); s.mLinearVelocity = Vec3(2.51758671f, 0, 1.45352936f); base = h; level = 0.0f; steps = 95; }
		}
		if (!free) s.mAllowedDOFs = locked; s.mLinearDamping = s.mAngularDamping = s.mFriction = s.mRestitution = 0.0f; s.mAllowSleeping = false;
		BodyID id = bi.CreateAndAddBody(s, EActivation::Activate); float peak = -1, low = 1;
		for (int i = 0; i < steps; ++i) { ps.Update(1.0f / 60, 1, &ta, &js); float y = float(bi.GetPosition(id).GetY()) - base; peak = std::max(peak, y); low = std::min(low, y); }
		float tilt = ACos(std::clamp((bi.GetRotation(id) * Vec3::sAxisY()).GetY(), -1.0f, 1.0f));
		printf("%-34s %-7s peak %8.4f mm over the last level, lowest %8.4f mm, end %8.4f mm (should be %.1f), tilt %.4f rad\n", name, free ? "free" : "locked", 1000 * double(peak - level), 1000 * double(low), 1000 * double(float(bi.GetPosition(id).GetY()) - base), 1000 * double(level), (double)tilt);
	}
}
