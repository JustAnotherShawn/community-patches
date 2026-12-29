// Independent checks for all six box faces. Same build instructions as rim.cpp.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <cstdio>
using namespace JPH;

static int Run()
{
	int casts = 0, missed = 0, accepted_departure = 0, two_misses = 0, late = 0, tilted = 0, invalid_points = 0;
	for (uint axis = 0; axis < 3; ++axis)
		for (float sign : {-1.f, 1.f})
			for (float rim : {-1.f, 1.f})
				for (float L : {1.f, 16.f})
					for (float scale : {1.f, 2.f, -2.f})
						for (float depth : {0.f, 8 * FLT_EPSILON})
							for (float z : {.125f, .5f})
							{
								uint edge = (axis + 2) % 3, side = (axis + 1) % 3;
								Vec3 center = Vec3::sZero(), half = Vec3::sReplicate(L);
								half.SetComponent(axis, 1);
								center.SetComponent(axis, sign * (1.5f - depth));
								center.SetComponent(edge, rim * (L + .5f - (L == 1? 8 : 16) * FLT_EPSILON));
								center.SetComponent(side, z * L);
								if (double(L) + .5 - double(center.Abs()[edge]) <= depth)
									continue; // The ground face must be the unique shortest axis.
								Vec3 a_scale(scale, 1.f, 1.f / scale), b_scale(1.f / scale, scale, 1.f);
								Ref<Shape> a = new BoxShape(Vec3::sReplicate(.5f) / a_scale.Abs(), 0.f);
								Ref<Shape> b = new BoxShape(half / b_scale.Abs(), 0.f);
								for (float tangent : {-1.f, 1.f})
									for (float motion : {-1.f, 1.f})
										for (bool both : {false, true})
										{
											++casts;
											Vec3 velocity = Vec3::sZero();
											velocity.SetComponent(axis, sign * motion * .0002f);
											velocity.SetComponent(edge, tangent);
											ShapeCast cast(a, a_scale, Mat44::sTranslation(center), velocity);
											ShapeCastSettings settings;
											if (both)
											{
												settings.mReturnDeepestPoint = true;
												settings.mBackFaceModeConvex = EBackFaceMode::CollideWithBackFaces;
											}
											ClosestHitCollisionCollector<CastShapeCollector> col;
											CollisionDispatch::sCastShapeVsShapeWorldSpace(cast, settings, b, b_scale, ShapeFilter(),
												Mat44::sIdentity(), SubShapeIDCreator(), SubShapeIDCreator(), col);
											if (!both && motion > 0)
											{
												accepted_departure += col.HadHit();
												continue;
											}
											if (!col.HadHit())
											{
												if (both) ++two_misses;
												else ++missed;
												continue;
											}
											const auto &hit = col.mHit;
											late += hit.mFraction != 0.0f;
											Vec3 expected = Vec3::sZero();
											expected.SetComponent(axis, -sign);
											tilted += !hit.mPenetrationAxis.NormalizedOr(Vec3::sZero()).IsClose(expected, Square(1.e-5f));
											const Vec3 p = hit.mContactPointOn1, q = hit.mContactPointOn2;
											bool good = p[axis] == sign * (1.f - depth) && q[axis] == sign;
											for (uint i : {edge, side})
												good &= p[i] == q[i] && (p - center).Abs()[i] <= .5f && q.Abs()[i] <= half[i];
											invalid_points += !good;
										}
							}
	std::printf("casts=%d misses=%d accepted_departures=%d two_sided_misses=%d nonzero_t=%d tilted=%d inexact_witness_pairs=%d\n",
		casts, missed, accepted_departure, two_misses, late, tilted, invalid_points);
	return missed + accepted_departure + two_misses + late + tilted + invalid_points > 0;
}

int main()
{
	RegisterDefaultAllocator();
	Factory::sInstance = new Factory;
	RegisterTypes();
	int result = Run();
	UnregisterTypes();
	delete Factory::sInstance;
	Factory::sInstance = nullptr;
	return result;
}
