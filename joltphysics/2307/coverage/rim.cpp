// Repro for near-rim glancing casts. Link to the exact Jolt version under test.
// No inputs. --rows prints the failing default cases and the two-sided diagnostics.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <cstdio>
#include <cstring>
using namespace JPH;

struct Stats {
	int casts = 0, misses = 0, sphere_misses = 0, late = 0, two_misses = 0, culled = 0;
};

static void Run(bool rows, float tolerance)
{
	Ref<Shape> box = new BoxShape(Vec3::sReplicate(0.5f), 0.0f);
	Ref<Shape> ball = new SphereShape(0.5f);
	Stats n;
	for (float L : {1.f, 2.f, 4.f, 8.f, 10.f, 16.f, 20.f, 32.f, 50.f, 64.f, 128.f,
			200.f, 256.f, 300.f, 400.f, 512.f, 600.f, 800.f, 1000.f, 1024.f, 1500.f, 2000.f, 2048.f})
	{
		Ref<Shape> floor = new BoxShape(Vec3(L, 1, L), 0.0f);
		for (bool sphere : {false, true})
			for (float dx : {0.f, 1.e-6f, 5.e-6f, 1.e-5f, 2.e-5f, 5.e-5f, 9.e-5f, .0001f, .001f})
				for (float depth : {0.f, 1.e-6f, 5.e-6f, 1.e-5f, 2.e-5f, 5.e-5f, 9.e-5f})
					for (float z : {0.f, .125f, .25f, .5f, .75f})
					{
						// Check *rounded* positions. Exclude boxes for which Y isn't the unique shallowest axis.
						Vec3 p(L + (sphere? 0.f : .5f) - dx, 1.5f - depth, z * L);
						if (!sphere && double(L) + 0.5 - double(p.GetX()) <= 1.5 - double(p.GetY()))
							continue;
						++n.casts;
						ShapeCast cast(sphere? ball : box, Vec3::sOne(), Mat44::sTranslation(p), Vec3(1, -.0002f, 0));
						ShapeCastSettings settings;
						if (tolerance >= 0)
							settings.mCollisionTolerance = tolerance;
						auto query = [&](ClosestHitCollisionCollector<CastShapeCollector> &result)
						{
							CollisionDispatch::sCastShapeVsShapeWorldSpace(cast, settings, floor, Vec3::sOne(),
								ShapeFilter(), Mat44::sIdentity(), SubShapeIDCreator(), SubShapeIDCreator(), result);
						};
						ClosestHitCollisionCollector<CastShapeCollector> normal, both;
						query(normal);
						settings.mBackFaceModeConvex = EBackFaceMode::CollideWithBackFaces;
						settings.mReturnDeepestPoint = true;
						query(both);
						if (!both.HadHit())
							++n.two_misses;
						if (normal.HadHit())
						{
							if (normal.mHit.mFraction != 0.0f)
								++n.late;
							continue;
						}
						++n.misses;
						n.sphere_misses += sphere;
						if (!both.HadHit())
							continue;
						const Vec3 axis = both.mHit.mPenetrationAxis.NormalizedOr(Vec3::sZero());
						float dot = cast.mDirection.Dot(axis);
						n.culled += dot < 0;
						if (rows && tolerance < 0)
							std::printf("id=%05d L=%g ball=%d p=(%.9g,%.9g,%.9g) t=%g n=(%.8g,%.8g,%.8g) dot=%.8g\n",
								n.casts, L, int(sphere), p.GetX(), p.GetY(), p.GetZ(), both.mHit.mFraction,
								axis.GetX(), axis.GetY(), axis.GetZ(), dot);
					}
	}
	std::printf("tol=%g cases=%d misses=%d ball_misses=%d nonzero_t=%d two_sided_misses=%d missed_with_negative_dot=%d\n",
		tolerance < 0? ShapeCastSettings().mCollisionTolerance : tolerance, n.casts, n.misses,
		n.sphere_misses, n.late, n.two_misses, n.culled);
}

int main(int argc, char **argv)
{
	RegisterDefaultAllocator();
	Factory::sInstance = new Factory;
	RegisterTypes();
	for (float t : {-1.f, .001f, .00001f, .000001f, .0000001f})
		Run(argc > 1 && std::strcmp(argv[1], "--rows") == 0, t);
	UnregisterTypes();
	delete Factory::sInstance;
	Factory::sInstance = nullptr;
}
