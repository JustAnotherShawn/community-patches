// One tick of a box that crosses a level joint while its rear still covers a lower tile across several layouts.
// joint 0 plain, 1 staggered rows (forward tiles shifted half a tile), 2 forward tile wider, 3 forward tile narrower than the body's track but level (rest of the way is open),
// 4 floor turned by 0.3 rad, 5 floor 1 km from the origin inside its compound, 6 floor body 1 km from the origin, 7 scaled floor, 8 floor turned by 0.3 rad AND 200 m off, 9 body turned 20 degrees on the plain joint
// 10 square grid with the body over a crossing, 11 bricks (two tiles behind, one in front), 12 the level tile behind only carries half of the body, so half of the forward edge is open
// step in mm on the forward tiles: 0 = level: nothing may happen. Real steps are controls: compare builds.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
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
	const char *names[] = { "plain", "staggered", "forward wider", "forward narrower", "floor turned", "tiles 1 km off", "body 1 km off", "scaled floor", "turned, 200 m off", "mover turned 20 deg", "square grid", "brick wall", "open in front" }; const bool dump = getenv("DUMP") != nullptr;
	for (int lay = 0; lay < 13; ++lay) for (float step : { 0.0f, 0.00001f, 0.0001f, 0.001f, 0.005f, -0.001f })
	{
		int n = 0, kicked = 0; float worst_up = 0, worst_slow = 0;
		for (float rear : { 0.0f, -0.0001f, -0.001f, -0.005f }) for (float offset : { 0.0001f, 0.001f, 0.003f, 0.005f, 0.008f }) for (float speed : { 0.5f, 2.0f, 5.0f, 9.0f }) for (int reverse = 0; reverse < 2; ++reverse) for (int locked = 0; locked < 2; ++locked)
		{
			PhysicsSystem ps; ps.Init(8, 0, 64, 64, bpl, of, pf); BodyInterface &bi = ps.GetBodyInterface();
			struct T { Vec3 p, h; }; Array<T> t; const float w = 0.1875f;
			auto add = [&](float x, float y, float z, float hz) { t.push_back({ Vec3(x, y - 0.5f, z), Vec3(w, 0.5f, hz) }); };
			if (lay == 10 || lay == 11) { for (float z : { -1.0f, 1.0f }) { add(-3 * w, rear, z, 1); add(-w, 0, z, 1); } } else if (lay == 12) { add(-3 * w, rear, 0, 1); add(-w, 0, -0.5f, 0.5f); } else { add(-3 * w, rear, 0, 1); add(-w, 0, 0, 1); }
			if (lay == 1 || lay == 10) { add(w, step, -1, 1); add(w, step, 1, 1); } else add(w, step, 0, lay == 2 ? 2.0f : lay == 3 ? 0.15f : 1.0f);
			if (reverse) std::reverse(t.begin(), t.end());
			const float ang = lay == 4 || lay == 8 ? 0.3f : 0.0f; const Quat q = Quat::sRotation(Vec3::sAxisY(), ang); const Vec3 far = lay == 5 ? Vec3(1000, 0, 700) : lay == 8 ? Vec3(200, 0, -150) : Vec3::sZero(); const Vec3 body_far = lay == 6 ? Vec3(1000, 0, 700) : Vec3::sZero(); const Vec3 sc = lay == 7 ? Vec3(1.7f, 1.0f, 0.6f) : Vec3::sOne();
			StaticCompoundShapeSettings cs; for (T &k : t) cs.AddShape(far + q * (k.p / sc), q, new BoxShape(k.h / sc, 0.03f * std::min(1.0f, 1.0f / sc.GetX())));
			if (lay == 5 || lay == 8) cs.AddShape(Vec3(0, -50, 0), Quat::sIdentity(), new BoxShape(Vec3::sReplicate(0.5f))); // keeps the centre of mass away from the tiles
			Ref<Shape> floor = cs.Create().Get(); if (lay == 7) floor = new ScaledShape(floor, sc);
			bi.CreateAndAddBody(BodyCreationSettings(floor, RVec3(body_far), Quat::sIdentity(), EMotionType::Static, 0), EActivation::DontActivate);
			BodyCreationSettings s(new BoxShape(Vec3::sReplicate(0.25f), 0), RVec3(body_far + far + q * Vec3(-0.25f - offset, 0.25f, 0)), q, EMotionType::Dynamic, 0); if (lay == 9) { Quat r = Quat::sRotation(Vec3::sAxisY(), DegreesToRadians(20)); float reach = 0.25f * (Cos(DegreesToRadians(20)) + Sin(DegreesToRadians(20))); s.mPosition = RVec3(-reach - offset, 0.25f, 0); s.mRotation = r; }
			s.mLinearVelocity = q * Vec3(speed, 0, 0); s.mFriction = s.mRestitution = s.mLinearDamping = s.mAngularDamping = 0; if (locked) s.mAllowedDOFs = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ;
			BodyID id = bi.CreateAndAddBody(s, EActivation::Activate); if (ps.Update(1.0f / 60, 1, &ta, &js) != EPhysicsUpdateError::None) abort();
			Vec3 v = q.Conjugated() * bi.GetLinearVelocity(id); ++n; bool k = std::abs(v.GetX() - speed) > 0.01f || std::abs(v.GetY()) > 0.01f; kicked += k; worst_up = std::max(worst_up, std::abs(v.GetY())); worst_slow = std::max(worst_slow, speed - v.GetX());
			if (dump) printf("%d %g %g %g %g %d %d %.5f %.5f\n", lay, (double)step, (double)rear, (double)offset, (double)speed, reverse, locked, (double)v.GetX(), (double)v.GetY());
		}
		if (!dump) printf("%-20s step %6.2f mm: %d cases, kicked %3d, largest vertical speed %.3f, largest slow down %.3f m/s\n", names[lay], 1000 * (double)step, n, kicked, (double)worst_up, (double)worst_slow);
	}
}
