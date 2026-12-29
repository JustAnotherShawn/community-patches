// stairs [count] [seed] : one body slides without friction over a row of tiles whose tops are at different heights (several levels, up and down).
// The support budget keeps two levels apart and lets further levels share a contact constraint. This test puts a body on three and more
// levels at the same time, with the tiles in any order, cut into pieces, and travelled in both directions.
// Layouts (heights in mm, tile length WIDTH = 0.5 m, the body is 0.6 to 1.2 m long):
//   0: 0 0.5 0.5 0.5      1: 0 3 2.03 3.97     2: 3.97 2.03 3 0     3: 0 0.5 1 1.5     4: 1.5 1 0.5 0     5: 0 0.9 0 0.9 0
//   6: 0 0.05 0.1 0.15 0.2     7: 0 5 10 15     8: 0 0 0 0     9: 0 0.3 2.5 0.3 0     HEIGHTS="..." replaces them all by one layout
// What must hold (no friction): the body arrives, it ends on the last level, it is never thrown higher than the highest tile + max(1 mm, biggest step),
// it never sits lower than the tile under its centre, and its speed is that of a frictionless climb of all the steps up (within 10%).
// A body with less than 1.3 times the energy for the steps up is not judged.
// ENV: SUB=<n> every tile is cut into n pieces of the same height (other sub shapes, same geometry), REVERSE=1 the tiles are inserted in reverse order,
// LOCK=1 no rotation, MU=<friction> (then the speed is not judged), SHARP=1 tiles and body without convex radius, KIN=1 the floor is a kinematic body,
// TILT=<deg> gravity leans by that angle (a slope; speed not judged), SPEC=<m> SLOP=<m> MTOL=<m> speculative distance, penetration slop and manifold tolerance,
// DROPMM=<mm> the body starts that much above the floor and falls onto it while it slides (LEAD=<m> how far before the first seam, default 0.5),
// PITCH=<rad/s> the body starts with that angular velocity about z (negative: nose down),
// FIXED="<yaw deg> <speed> <half size> <half height>" one fixed box instead of random bodies,
// STEPS=<n> collision steps, WIDTH=<m>, SHOW=n prints flagged cases, TRACE=<case> FROM=<x> TO=<x> prints the motion and every contact manifold of one case.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <random>
#include <vector>
#include <sstream>
#include <cstdio>
#include <algorithm>
using namespace JPH;
struct BPL final : BroadPhaseLayerInterface { uint GetNumBroadPhaseLayers() const override { return 1; } BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer) const override { return BroadPhaseLayer(0); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
	const char *GetBroadPhaseLayerName(BroadPhaseLayer) const override { return "l"; }
#endif
};
static bool sTrace = false; static int sStep = 0;
struct Listener final : ContactListener
{
	void Trace(const char *what, const Body &b1, const Body &b2, const ContactManifold &m)
	{
		if (!sTrace) return; const bool first = b1.IsDynamic(); Vec3 n = first ? m.mWorldSpaceNormal : -m.mWorldSpaceNormal; RVec3 com = first ? b1.GetCenterOfMassPosition() : b2.GetCenterOfMassPosition();
		printf("      step %d %s piece %u normal %.5f %.5f %.5f depth %.3f mm points %d:", sStep, what, (first ? m.mSubShapeID2 : m.mSubShapeID1).GetValue(), (double)n.GetX(), (double)n.GetY(), (double)n.GetZ(), 1000 * (double)m.mPenetrationDepth, (int)m.mRelativeContactPointsOn1.size());
		for (uint i = 0; i < m.mRelativeContactPointsOn1.size(); ++i) { Vec3 a = Vec3(m.GetWorldSpaceContactPointOn1(i) - com), b = Vec3(m.GetWorldSpaceContactPointOn2(i) - com); if (!first) std::swap(a, b); printf(" (x %.3f gap %.3f mm)", (double)a.GetX(), 1000 * (double)(b - a).Dot(n)); }
		printf("\n");
	}
	void OnContactAdded(const Body &b1, const Body &b2, const ContactManifold &m, ContactSettings &) override { Trace("added", b1, b2, m); }
	void OnContactPersisted(const Body &b1, const Body &b2, const ContactManifold &m, ContactSettings &) override { Trace("kept ", b1, b2, m); }
};
static float env(const char *n, float d) { const char *e = getenv(n); return e ? float(atof(e)) : d; }
int main(int c, char **v)
{
	RegisterDefaultAllocator(); Factory::sInstance = new Factory; RegisterTypes(); long N = c > 1 ? atol(v[1]) : 240; unsigned seed = c > 2 ? unsigned(atol(v[2])) : 1; int show = getenv("SHOW") ? atoi(getenv("SHOW")) : 0;
	const bool lock = getenv("LOCK") != nullptr, reverse = getenv("REVERSE") != nullptr, sharp = getenv("SHARP") != nullptr, kin = getenv("KIN") != nullptr;
	const int sub = int(env("SUB", 1)), steps = int(env("STEPS", 1)); const long trace = getenv("TRACE") ? atol(getenv("TRACE")) : -1; const float trace_from = env("FROM", -1.0e9f), trace_to = env("TO", 1.0e9f); Listener listener; const float mu = env("MU", 0), width = env("WIDTH", 0.5f), tilt_deg = env("TILT", 0), lead_extra = env("LEAD", 0.5f);
	std::vector<std::vector<float>> layouts = { { 0, 0.5f, 0.5f, 0.5f }, { 0, 3, 2.03f, 3.97f }, { 3.97f, 2.03f, 3, 0 }, { 0, 0.5f, 1, 1.5f }, { 1.5f, 1, 0.5f, 0 }, { 0, 0.9f, 0, 0.9f, 0 }, { 0, 0.05f, 0.1f, 0.15f, 0.2f }, { 0, 5, 10, 15 }, { 0, 0, 0, 0 }, { 0, 0.3f, 2.5f, 0.3f, 0 } };
	if (getenv("HEIGHTS")) { std::istringstream in(getenv("HEIGHTS")); std::vector<float> h; float x; while (in >> x) h.push_back(x); layouts = { h }; }
	TempAllocatorMalloc ta; JobSystemSingleThreaded js(cMaxPhysicsJobs); BPL bpl; ObjectVsBroadPhaseLayerFilter of; ObjectLayerPairFilter pf;
	for (size_t li = 0; li < layouts.size(); ++li)
	{
		const std::vector<float> &hmm = layouts[li]; const int nt = int(hmm.size()); double up = 0, biggest = 0, top = 0; for (int k = 0; k < nt; ++k) { top = std::max(top, 0.001 * double(hmm[size_t(k)])); if (k > 0) { double d = 0.001 * double(hmm[size_t(k)] - hmm[size_t(k - 1)]); biggest = std::max(biggest, std::abs(d)); if (d > 0) up += d; } }
		// Tile k covers x from edge[k] to edge[k + 1]: a long first and last tile, the others are <width> long
		std::vector<float> edge(size_t(nt + 1)); edge[0] = -6.0f; for (int k = 1; k < nt; ++k) edge[size_t(k)] = width * float(k - 1); edge[size_t(nt)] = edge[size_t(nt - 1)] + 6.0f;
		std::mt19937 g(seed + 131u * unsigned(li)); std::uniform_real_distribution<float> U(0, 1); long n = 0, skipped = 0, stopped = 0, slow = 0, thrown = 0, sunk = 0, end_wrong = 0; double worst_peak = 0, worst_sink = 0;
		for (long i = 0; i < N; ++i)
		{
			int shape = int(i / 2 % 3); float cr = sharp ? 0.0f : i % 5 == 3 ? 0.02f : i % 5 == 4 ? 0.0f : 0.05f, a = 0.3f + 0.3f * U(g), b = 0.3f + 0.3f * U(g); static const float speeds[] = { 0.5f, 1.0f, 2.0f, 3.0f, 6.0f };
			float speed = speeds[i / 6 % 5] * (0.9f + 0.2f * U(g)), skew = i % 2 ? DegreesToRadians(30.0f) : 0.0f, yaw = 6.28f * U(g), phase = U(g) / 60.0f;
			if (getenv("FIXED")) { float fy, fs, fa, fb; sscanf(getenv("FIXED"), "%f %f %f %f", &fy, &fs, &fa, &fb); yaw = DegreesToRadians(fy); speed = fs; a = fa; b = fb; shape = 0; cr = 0.05f; skew = 0; phase = 0; }
			const double across = double(speed) * double(Cos(skew)); if (across * across < 1.3 * 2.0 * 9.81 * up) { ++skipped; continue; }
			PhysicsSystem ps; ps.Init(8, 0, 256, 256, bpl, of, pf); ps.SetContactListener(&listener); BodyInterface &bi = ps.GetBodyInterface(); PhysicsSettings st = ps.GetPhysicsSettings();
			st.mSpeculativeContactDistance = env("SPEC", st.mSpeculativeContactDistance); st.mPenetrationSlop = env("SLOP", st.mPenetrationSlop); st.mManifoldTolerance = env("MTOL", st.mManifoldTolerance); ps.SetPhysicsSettings(st);
			if (tilt_deg != 0) ps.SetGravity(Quat::sRotation(Vec3::sAxisZ(), DegreesToRadians(tilt_deg)) * Vec3(0, -9.81f, 0));
			StaticCompoundShapeSettings cs; struct Piece { float x0, x1, h; }; std::vector<Piece> pieces;
			for (int k = 0; k < nt; ++k) { int parts = k == 0 || k == nt - 1 ? 1 : sub; for (int q = 0; q < parts; ++q) pieces.push_back({ edge[size_t(k)] + (edge[size_t(k + 1)] - edge[size_t(k)]) * float(q) / float(parts), edge[size_t(k)] + (edge[size_t(k + 1)] - edge[size_t(k)]) * float(q + 1) / float(parts), 0.001f * hmm[size_t(k)] }); }
			if (reverse) std::reverse(pieces.begin(), pieces.end());
			for (const Piece &p : pieces) cs.AddShape(Vec3(0.5f * (p.x0 + p.x1), p.h - 0.5f, 0), Quat::sIdentity(), new BoxShape(Vec3(0.5f * (p.x1 - p.x0), 0.5f, 8.0f), sharp ? 0.0f : std::min(0.05f, 0.2f * (p.x1 - p.x0))));
			bi.CreateAndAddBody(BodyCreationSettings(cs.Create().Get(), RVec3::sZero(), Quat::sIdentity(), kin ? EMotionType::Kinematic : EMotionType::Static, 0), kin ? EActivation::Activate : EActivation::DontActivate);
			Ref<Shape> B; if (shape == 0) B = new BoxShape(Vec3(a, b, a), cr); else if (shape == 1) B = new CylinderShape(b, a, cr); else { Array<Vec3> p; for (int k = 0; k < 12; ++k) p.push_back(Vec3(a * Cos(float(k) * JPH_PI / 3), k < 6 ? -b : b, a * Sin(float(k) * JPH_PI / 3))); B = ConvexHullShapeSettings(p, cr).Create().Get(); }
			Vec3 dir(Cos(skew), 0, Sin(skew)); float lead = (lead_extra + 1.5f * a) / Cos(skew) + speed * (0.2f + phase);
			BodyCreationSettings s(B, RVec3(Vec3(0, 0.001f * hmm[0] + b + 0.001f * env("DROPMM", 0), 0) - lead * dir), Quat::sRotation(Vec3::sAxisY(), yaw), EMotionType::Dynamic, 0); s.mFriction = mu; s.mRestitution = 0; s.mLinearDamping = s.mAngularDamping = 0; s.mLinearVelocity = speed * dir; s.mAngularVelocity = Vec3(0, 0, env("PITCH", 0)); s.mAllowSleeping = false;
			if (lock) s.mAllowedDOFs = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ;
			BodyID id = bi.CreateAndAddBody(s, EActivation::Activate); ++n;
			const float finish = edge[size_t(nt - 1)] + 1.5f * a + 1.0f; const double ideal = std::sqrt(double(speed) * double(speed) - 2.0 * 9.81 * up); const int max_steps = int(2.0 * 60.0 * double(lead * Cos(skew) + finish) / ideal) + 240;
			double peak = -1, sink = 0, y_end = 0; float x_end = 0; int k = 0;
			for (; k < max_steps; ++k)
			{
				sStep = k; sTrace = trace == i && x_end + 0.1f * speed > trace_from && x_end < trace_to; if (ps.Update(1.0f / 60, steps, &ta, &js) != EPhysicsUpdateError::None) { printf("update error\n"); return 1; }
				Vec3 p = Vec3(bi.GetPosition(id)); double y = double(p.GetY()) - double(b); peak = std::max(peak, y); y_end = y; x_end = p.GetX(); if (sTrace) { Vec3 w = bi.GetLinearVelocity(id); printf("    step %d x %.4f height %.4f mm velocity %.4f %.4f\n", k, (double)p.GetX(), 1000 * y, (double)w.GetX(), (double)w.GetY()); }
				int under = 0; while (under < nt - 1 && p.GetX() > edge[size_t(under + 1)]) ++under; if (lock) sink = std::max(sink, 0.001 * double(hmm[size_t(under)]) - y);
				if (x_end > finish) break;
			}
			Vec3 vel = bi.GetLinearVelocity(id); const double v_end = double(Vec3(vel.GetX(), 0, vel.GetZ()).Length()), last = 0.001 * double(hmm[size_t(nt - 1)]), tol = 1.0e-4 + 0.05 * biggest; bool bad = false;
			if (x_end <= finish) { ++stopped; bad = true; }
			else { if (mu == 0 && tilt_deg == 0 && v_end < 0.9 * ideal - 0.02) { ++slow; bad = true; } if (std::abs(y_end - last) > tol) { ++end_wrong; bad = true; } }
			if (peak > top + std::max(1.0e-3, biggest)) { ++thrown; bad = true; } worst_peak = std::max(worst_peak, peak - top);
			if (sink > tol) { ++sunk; bad = true; } worst_sink = std::max(worst_sink, sink);
			if (bad && show-- > 0) printf("  %ld shape %d cr %g a %.3f b %.3f speed %.3f skew %g: %s peak %.3f mm over the top, sink %.3f mm, end %.3f mm (level %.3f), speed at the end %.3f (frictionless %.3f)\n", i, shape, (double)cr, (double)a, (double)b, (double)speed, (double)RadiansToDegrees(skew), x_end > finish ? "arrived" : "did not arrive", 1000 * (peak - top), 1000 * sink, 1000 * y_end, 1000 * last, v_end, ideal);
		}
		printf("layout %zu:", li); for (float h : hmm) printf(" %g", (double)h);
		printf(" mm | judged %ld (too slow to judge %ld) | stopped %ld slowed %ld | thrown up %ld (worst %.1f mm over the top) | below the tile under it %ld (worst %.2f mm) | wrong end height %ld\n", n, skipped, stopped, slow, thrown, 1000 * worst_peak, sunk, 1000 * worst_sink, end_wrong); fflush(stdout);
	}
}
