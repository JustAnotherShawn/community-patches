// sweep_exact : sphere sweeps with exactly representable numbers, so the right fraction is known without a reference calculation.
//  end     : the sphere reaches the triangle exactly at the end of the sweep (fraction 1, must hit), one float step short (no hit), exactly at the start (fraction 0)
//  mirror  : the same with the triangle given through a scale of (-1, 1, 1), (1, 1, -1) and (1, -1, 1) (the last one turns the triangle over: only hit when back faces count)
//  stored  : two triangles at different heights through one collector, in both orders: the nearer one must win. A hit at the start with depth must keep later hits out.
//  tilted  : the same end point cases for a plane and a sweep rotated by 90 degree steps and with dyadic slopes
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CastSphereVsTriangles.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <cstdio>
#include <cmath>
using namespace JPH;
static long gChecks = 0, gBad = 0;
static void expect(bool ok, const char *what, double a, double b, double c) { ++gChecks; if (!ok) { if (gBad++ < 12) printf("  wrong: %s (%g %g %g)\n", what, a, b, c); } }
struct Tri { Vec3 a, b, c; };
static bool sweep(float r, Vec3 start, Vec3 dir, const Tri *t, int n, Vec3 scale, bool back, float &f, Quat rot = Quat::sIdentity())
{
	SphereShape sphere(r); sphere.SetEmbedded(); ShapeCast cast(&sphere, Vec3::sOne(), Mat44::sTranslation(rot * start), rot * dir); ShapeCastSettings s; s.mBackFaceModeTriangles = back ? EBackFaceMode::CollideWithBackFaces : EBackFaceMode::IgnoreBackFaces;
	ClosestHitCollisionCollector<CastShapeCollector> col; CastSphereVsTriangles caster(cast, s, scale, Mat44::sRotation(rot), {}, col);
	for (int i = 0; i < n; ++i) caster.Cast(t[i].a, t[i].b, t[i].c, 0b111, SubShapeID());
	f = col.HadHit() ? col.mHit.mFraction : -1; return col.HadHit();
}
int main()
{
	RegisterDefaultAllocator(); Factory::sInstance = new Factory; RegisterTypes(); float f;
	const Tri up{Vec3(-8, 0, -8), Vec3(-8, 0, 8), Vec3(8, 0, 8)}; // faces +y
	for (float r : {0.25f, 0.5f, 1.0f, 3.0f}) for (float L : {0.125f, 1.0f, 4.0f, 64.0f}) for (float x : {-6.0f, -2.5f, 0.0f}) for (int q = 0; q < 24; ++q)
	{
		// 24 rotations that keep every number exact
		static const Quat base[6] = {Quat::sIdentity(), Quat(0.70710678f, 0, 0, 0.70710678f), Quat(1, 0, 0, 0), Quat(-0.70710678f, 0, 0, 0.70710678f), Quat(0, 0, 0.70710678f, 0.70710678f), Quat(0, 0, -0.70710678f, 0.70710678f)};
		Mat44 m = Mat44::sRotation(base[q / 4]) * Mat44::sRotation(Quat::sRotation(Vec3::sAxisY(), 0.5f * JPH_PI * float(q % 4))); for (int c = 0; c < 3; ++c) { Vec3 col = m.GetColumn3(c); col = Vec3(std::round(col.GetX()), std::round(col.GetY()), std::round(col.GetZ())); m.SetColumn3(c, col); }
		Quat rot = m.GetQuaternion(); Tri t{m * up.a, m * up.b, m * up.c}; Vec3 z(0.5f, 0, 1.0f); auto go = [&](Vec3 start, Vec3 dir, Vec3 scale, bool back) { SphereShape sphere(r); sphere.SetEmbedded(); ShapeCast cast(&sphere, Vec3::sOne(), Mat44::sTranslation(m * start), m.Multiply3x3(dir)); ShapeCastSettings s; s.mBackFaceModeTriangles = back ? EBackFaceMode::CollideWithBackFaces : EBackFaceMode::IgnoreBackFaces; ClosestHitCollisionCollector<CastShapeCollector> col; CastSphereVsTriangles caster(cast, s, scale, Mat44::sIdentity(), {}, col); caster.Cast(scale * t.a, scale * t.b, scale * t.c, 0b111, SubShapeID()); f = col.HadHit() ? col.mHit.mFraction : -1; return col.HadHit(); };
		(void)rot;
		for (float slope : {0.0f, 0.5f, 1.0f})
		{
			Vec3 dir(-slope, -L, 0), start(x, r + L, 1.0f); // moves sideways by at most 2, stays over the triangle
			const char *w = slope == 0 ? "end of the sweep" : "end of a slanted sweep";
			expect(go(start, dir, Vec3::sOne(), false) && f == 1.0f, w, r, L, f);
			expect(go(start, 0.5f * dir, Vec3::sOne(), false) == false, "half way must not hit", r, L, f);
			expect(go(start, 2.0f * dir, Vec3::sOne(), false) && f == 0.5f, "twice as far hits half way", r, L, f);
			expect(go(start + Vec3(0, std::nextafter(r + L, 1e9f) - (r + L), 0), dir, Vec3::sOne(), false) == false || f >= 1.0f - 1e-6f, "one step higher", r, L, f);
			expect(go(Vec3(x, r, 1.0f), dir, Vec3::sOne(), false) && f == 0.0f, "start on the triangle", r, L, f);
			expect(go(Vec3(x, -r - L, 1.0f), -dir, Vec3::sOne(), false) == false, "from below, back faces ignored", r, L, f);
			expect(go(Vec3(x, -r - L, 1.0f), -dir, Vec3::sOne(), true) && f == 1.0f, "from below, back faces count", r, L, f);
		}
	}
	printf("end points and rotations: %ld checks, %ld wrong\n", gChecks, gBad); long c0 = gChecks, b0 = gBad;
	// mirrored scale: the caster gets the plain triangle and the scale, so the triangle that counts is the mirror image and it faces the mirrored way
	for (float r : {0.5f, 1.0f}) for (float L : {1.0f, 4.0f}) for (Vec3 scale : {Vec3(-1, 1, 1), Vec3(1, 1, -1), Vec3(-1, 1, -1), Vec3(1, -1, 1), Vec3(-1, -1, -1), Vec3(2, 1, 0.5f), Vec3(-2, 1, 0.5f)})
	{
		bool down = scale.GetY() < 0; Vec3 above = scale * Vec3(-2, 0, 3) + Vec3(0, r + L, 0), below = scale * Vec3(-2, 0, 3) - Vec3(0, r + L, 0);
		bool hit = sweep(r, above, Vec3(0, -L, 0), &up, 1, scale, false, f); expect(down ? !hit : (hit && f == 1.0f), "mirrored scale, from above", r, L, f);
		hit = sweep(r, above, Vec3(0, -2 * L, 0), &up, 1, scale, true, f); expect(hit && f == 0.5f, "mirrored scale, from above, both sides count", r, L, f);
		hit = sweep(r, below, Vec3(0, L, 0), &up, 1, scale, false, f); expect(down ? (hit && f == 1.0f) : !hit, "mirrored scale, from below", r, L, f);
		hit = sweep(r, below, Vec3(0, 2 * L, 0), &up, 1, scale, true, f); expect(hit && f == 0.5f, "mirrored scale, from below, both sides count", r, L, f);
	}
	printf("mirrored scale: %ld checks, %ld wrong\n", gChecks - c0, gBad - b0); c0 = gChecks; b0 = gBad;
	// stored hits
	for (float r : {0.5f, 1.0f}) for (int order = 0; order < 2; ++order)
	{
		Tri hi{Vec3(-8, 2, -8), Vec3(-8, 2, 8), Vec3(8, 2, 8)}, lo = up, t[2] = {order ? hi : lo, order ? lo : hi};
		expect(sweep(r, Vec3(-2, 2 + r + 2, 3), Vec3(0, -8, 0), t, 2, Vec3::sOne(), false, f) && f == 0.25f, "nearer triangle wins", r, order, f);
		// start 0.25 deep in the higher triangle: a hit at the start, the lower triangle is further away
		expect(sweep(r, Vec3(-2, 2 + r - 0.25f, 3), Vec3(0, -8, 0), t, 2, Vec3::sOne(), false, f) && f == 0.0f, "overlap at the start wins", r, order, f);
		// exactly at the end of the sweep on the lower one, the higher one is passed on the way
		expect(sweep(r, Vec3(-2, 2 + r + 6, 3), Vec3(0, -8, 0), t, 2, Vec3::sOne(), false, f) && f == 0.75f, "first of two", r, order, f);
	}
	printf("stored hits: %ld checks, %ld wrong\n", gChecks - c0, gBad - b0);
	printf("total %ld checks, %ld wrong\n", gChecks, gBad);
}
