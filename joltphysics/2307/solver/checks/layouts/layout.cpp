// One Jolt tick at a three-tile seam. Compare each wrapped floor with an equivalent unwrapped layout.
// The two reference layouts use the same radius and equivalent baked geometry.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/Shape/ScaleHelpers.h>
#include <cstdio>
#include <cmath>
#include <cstdlib>
using namespace JPH;

struct Layers final : BroadPhaseLayerInterface
{
	uint GetNumBroadPhaseLayers() const override { return 1; }
	BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer) const override { return BroadPhaseLayer(0); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
	const char *GetBroadPhaseLayerName(BroadPhaseLayer) const override { return "world"; }
#endif
};

enum class Kind { Baked, Scaled, Separate, RearSeparate, FrontSeparate };
struct Layout
{
	const char *name;
	Kind kind;
	Vec3 scale;
	float radius;
	float yaw = 0;
	bool grid = false;
};

int main()
{
	RegisterDefaultAllocator();
	Factory::sInstance = new Factory;
	RegisterTypes();
	{
		TempAllocatorMalloc tmp;
		JobSystemSingleThreaded jobs(cMaxPhysicsJobs);
		Layers layers;
		ObjectVsBroadPhaseLayerFilter filter;
		ObjectLayerPairFilter pairs;
		const Vec3 one = Vec3::sOne(), qc_scale(1.7f, 1.0f, 0.6f);
		const float qc_local_radius = 0.03f * (1.0f / qc_scale.GetX());
		const Layout layouts[] = {
			{ "plain", Kind::Baked, one, .03f },
			{ "identity", Kind::Scaled, one, .03f },
			{ "uniform", Kind::Scaled, Vec3::sReplicate(2), .015f },
			{ "stretched", Kind::Scaled, Vec3(2, 1, 4), .03f },
			{ "mirror", Kind::Scaled, Vec3(-2, 1, 4), .03f },
			{ "invert_y", Kind::Scaled, Vec3(1, -2, 1), .03f },
			{ "rot_baked", Kind::Baked, one, .03f, .3f },
			{ "grid_baked", Kind::Baked, one, .03f, 0, true },
			{ "rotated", Kind::Scaled, Vec3(2, 1, 4), .03f, .3f },
			{ "grid", Kind::Scaled, Vec3(2, 1, 4), .03f, 0, true },
			{ "qc_baked", Kind::Baked, one, ScaleHelpers::ScaleConvexRadius(qc_local_radius, qc_scale) },
			{ "qc_scaled", Kind::Scaled, qc_scale, qc_local_radius },
			{ "separate", Kind::Separate, one, .03f },
			{ "separate_rot", Kind::Separate, one, .03f, .3f },
			{ "rear_separate", Kind::RearSeparate, one, .03f },
			{ "front_separate", Kind::FrontSeparate, one, .03f },
		};
		struct Condition { int rise_um, slit_um; };
		const Condition conditions[] = { {0,0}, {10,0}, {100,0}, {1000,0}, {5000,0}, {-1000,0}, {0,50}, {0,101}, {0,1000}, {0,20000} };
		Array<Vec3> corners;
		for (float x : { -.25f, .25f })
			for (float y : { -.25f, .25f })
				for (float z : { -.25f, .25f })
					corners.push_back(Vec3(x, y, z));
		Ref<Shape> box_mover = new BoxShape(Vec3::sReplicate(.25f), 0);
		Ref<Shape> hull_mover = ConvexHullShapeSettings(corners, 0).Create().Get();
		puts("mover\tlayout\trise_um\tslit_um\trear_um\toffset_um\tspeed\treverse\tlocked\tvx\tvy\tvz\tspin");
		for (bool hull : { false, true })
			for (const Layout &l : layouts)
				for (const Condition &c : conditions)
					for (int rear : { 0, -100, -1000, -5000 })
						for (int offset : { 100, 1000, 3000, 5000, 8000 })
							for (float speed : { .5f, 2.f, 5.f, 9.f })
								for (bool reverse : { false, true })
									for (bool locked : { false, true })
									{
										PhysicsSystem ps;
										ps.Init(8, 0, 64, 64, layers, filter, pairs);
										BodyInterface &bi = ps.GetBodyInterface();
										const Quat q = Quat::sRotation(Vec3::sAxisY(), l.yaw);
										StaticCompoundShapeSettings floor;
										floor.SetEmbedded();
										for (int j = -1; j <= 1; ++j)
										{
											const int i = reverse? -j : j;
											const float x = .375f * float(i) - .1875f + (i > 0? float(c.slit_um) / 1e6f : 0);
											const float y = -.5f + float(i < 0? rear : i > 0? c.rise_um : 0) / 1e6f;
											const bool separate = l.kind == Kind::Separate || (l.kind == Kind::RearSeparate && i < 0) || (l.kind == Kind::FrontSeparate && i > 0);
											for (int tile = 0; tile < (l.grid? 2 : 1); ++tile)
											{
												const Vec3 p(x, y, l.grid? tile == 0? -1.f : 1.f : 0.f);
												Ref<Shape> shape = new BoxShape(Vec3(.1875f, .5f, 1) / l.scale.Abs(), l.radius);
												if (separate)
													bi.CreateAndAddBody(BodyCreationSettings(shape, RVec3(q * p), q, EMotionType::Static, 0), EActivation::DontActivate);
												else
													floor.AddShape(p / l.scale, Quat::sIdentity(), shape);
											}
										}
										if (l.kind != Kind::Separate)
										{
											Ref<Shape> shape = floor.Create().Get();
											if (l.kind == Kind::Scaled)
											{
												if (!shape->IsValidScale(l.scale)) std::abort();
												shape = new ScaledShape(shape, l.scale);
											}
											bi.CreateAndAddBody(BodyCreationSettings(shape, RVec3::sZero(), q, EMotionType::Static, 0), EActivation::DontActivate);
										}
										BodyCreationSettings box(hull? hull_mover : box_mover, RVec3(q * Vec3(-.25f - float(offset) / 1e6f, .25f, 0)), q, EMotionType::Dynamic, 0);
										box.mLinearVelocity = q * Vec3(speed, 0, 0);
										box.mFriction = box.mRestitution = box.mLinearDamping = box.mAngularDamping = 0;
										if (locked)
											box.mAllowedDOFs = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ;
										BodyID id = bi.CreateAndAddBody(box, EActivation::Activate);
										if (ps.Update(1.0f / 60, 1, &tmp, &jobs) != EPhysicsUpdateError::None)
											std::abort();
										Vec3 v = q.Conjugated() * bi.GetLinearVelocity(id);
										std::printf("%s\t%s\t%d\t%d\t%d\t%d\t%.1f\t%d\t%d\t%.9g\t%.9g\t%.9g\t%.9g\n", hull? "hull" : "box", l.name, c.rise_um, c.slit_um, rear, offset, double(speed), int(reverse), int(locked), double(v.GetX()), double(v.GetY()), double(v.GetZ()), double(bi.GetAngularVelocity(id).Length()));
									}
	}
	UnregisterTypes();
	delete Factory::sInstance;
}
