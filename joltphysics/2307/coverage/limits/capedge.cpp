// capedge [count] [seed] : the capsule from the reduced pose (half height 1, radius 1.5, a quarter turn about Z) along the lower Y/Z edge of a sharp box (0.25, 1.5, 1).
// The box is moved by -8..8 float steps in y and z, the whole pair is also rotated at random, three separation limits, both orders.
// Reference: certified search on the support functions (jref.h). Counts lost contacts and depths that are more than 1 mm off.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include "jref.h"
#include <random>
#include <cstdio>
using namespace JPH;
static float steps(float x, int n) { for (int i = 0; i < std::abs(n); ++i) x = std::nextafter(x, n > 0 ? 1e9f : -1e9f); return x; }
int main(int c, char **v)
{
	RegisterDefaultAllocator(); Factory::sInstance = new Factory; RegisterTypes(); long N = c > 1 ? atol(v[1]) : 40; std::mt19937 g(c > 2 ? unsigned(atol(v[2])) : 1); std::uniform_real_distribution<float> U(-1, 1);
	Ref<Shape> box = new BoxShape(Vec3(0.25f, 1.5f, 1.0f), 0.0f), capsule = new CapsuleShape(1.0f, 1.5f);
	for (int rotated = 0; rotated < 2; ++rotated)
	{
		long n = 0, lost = 0, off = 0, extra = 0; double worst = 0;
		for (long r = 0; r < (rotated ? N : 1); ++r)
		{
			Quat world = rotated ? Quat(U(g), U(g), U(g), U(g)).Normalized() : Quat::sIdentity(); Vec3 shift = rotated ? 3.0f * Vec3(U(g), U(g), U(g)) : Vec3::sZero();
			for (int i = -8; i <= 8; ++i) for (int j = -8; j <= 8; ++j)
			{
				Mat44 b = Mat44::sRotationTranslation(world, world * Vec3(0, steps(1.5f, i), steps(1.0f, j)) + shift), cm = Mat44::sRotationTranslation(world * Quat(0, 0, -0.70710677f, 0.70710677f), shift);
				JModel jm(box, b, capsule, cm); ref::Cert e = ref::certifyT(jm, 2e-5, 20000); double depth = 0.5 * (e.lo + e.hi);
				for (float sep : {0.0f, 0.02f, 0.5f}) for (bool rev : {false, true})
				{
					CollideShapeSettings s; s.mMaxSeparationDistance = sep; ClosestHitCollisionCollector<CollideShapeCollector> col;
					if (rev) CollisionDispatch::sCollideShapeVsShape(capsule, box, Vec3::sOne(), Vec3::sOne(), cm, b, SubShapeIDCreator(), SubShapeIDCreator(), s, col);
					else CollisionDispatch::sCollideShapeVsShape(box, capsule, Vec3::sOne(), Vec3::sOne(), b, cm, SubShapeIDCreator(), SubShapeIDCreator(), s, col);
					++n; bool want = depth > -double(sep) + 1e-4, may = depth > -double(sep) - 1e-4;
					if (!col.HadHit()) { lost += want; continue; }
					if (!may) { ++extra; continue; }
					double err = std::abs(double(col.mHit.mPenetrationDepth) - depth); worst = std::max(worst, err); off += err > 1e-3;
				}
			}
		}
		printf("%s: queries %ld lost %ld depth off >1 mm %ld (worst %.3g m) false hit %ld\n", rotated ? "rotated   " : "as written", n, lost, off, worst, extra);
	}
}
