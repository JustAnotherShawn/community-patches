// Moving tile grids and wider controls.
// RIDE = speed in m/s of platform and all riders. DRIFT = additional X speed.
// REVERSE=1 reverses tile insertion while preserving the geometry. MU sets friction on both sides.
// Drift uses short tests. Reported centre height is relative to the initial footprint.
// MAXC=700 with GRID=52 separates bodies initially. GRID=40 intentionally crowds them.
// cobbles [seed] : convex bodies on a static compound of many small box tiles whose tops differ slightly in height (cobblestones).
// The height guard keeps one manifold per supporting level. Measure the cost and check for lost support.
// ENV: MODE=rest (default) | slide | drop, DELTA=<mm> spread of the tile heights (default 0.2), TILE=<m> tile size (default 0.25), GRID=<n> tiles per side (default 40),
// NB=<n> bodies (default 100), SIZE=<m> half size of the bodies (default 0.3 to 0.5), PLATE=1 one plate of 4 x 4 m instead, MAXC=<n> contact constraint limit (default 8192),
// LEVELS=<n> number of different heights (default: all different), STEPS=<n> (default 240).
// rest: bodies are put 1 mm above the highest tile under them. Reported: manifolds per step at the end (contact callbacks added + persisted), update errors,
//       clearance = bottom centre of the body minus the highest tile under it (a resting body sits between -DELTA and 0), jitter = largest speed in the last 60 steps, time per step.
// slide: bodies in lanes of 1.2 m slide without friction at 3 m/s across the grid (LOCK=1 no rotation); the clearance is taken against the highest tile of the lane; reported: highest hop, speed lost, callbacks added and removed.
// drop: one box of 1 m falls DROP mm (default 5) flat onto the seam of two tiles with DELTA difference, its centre OFFSET m (default 0.1) on the side of the higher tile; reported: rebound, final tilt against the exact tilt, deepest penetration.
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
	std::atomic<long> added { 0 }, persisted { 0 }, removed { 0 }, points { 0 };
	void OnContactAdded(const Body &, const Body &, const ContactManifold &m, ContactSettings &) override { ++added; points += long(m.mRelativeContactPointsOn1.size()); }
	void OnContactPersisted(const Body &, const Body &, const ContactManifold &m, ContactSettings &) override { ++persisted; points += long(m.mRelativeContactPointsOn1.size()); }
	void OnContactRemoved(const SubShapeIDPair &) override { ++removed; }
};
static float env(const char *n, float d) { const char *e = getenv(n); return e ? float(atof(e)) : d; }
int main(int c, char **v)
{
	RegisterDefaultAllocator(); Factory::sInstance = new Factory; RegisterTypes(); unsigned seed = c > 1 ? unsigned(atol(v[1])) : 1;
	const char *mode = getenv("MODE") ? getenv("MODE") : "rest"; const bool slide = !strcmp(mode, "slide"), drop = !strcmp(mode, "drop"), plate = getenv("PLATE") != nullptr;
	const float delta = 0.001f * env("DELTA", 0.2f), tile = env("TILE", 0.25f), size = env("SIZE", 0.0f); const int grid = drop ? 2 : int(env("GRID", 40)), nb = drop || plate ? 1 : slide ? std::max(1, int((env("TILE", 0.25f) * env("GRID", 40) - 2.0f) / 1.2f)) : int(env("NB", 100)), levels = int(env("LEVELS", 0)), steps = int(env("STEPS", slide ? int(20.0f * (env("TILE", 0.25f) * env("GRID", 40) - 3.0f)) : 240)); const float drop_height = 0.001f * env("DROP", 5.0f), offset = env("OFFSET", 0.1f);
	TempAllocatorMalloc ta; JobSystemSingleThreaded js(cMaxPhysicsJobs); BPL bpl; ObjectVsBroadPhaseLayerFilter of; ObjectLayerPairFilter pf; std::mt19937 g(seed); std::uniform_real_distribution<float> U(0, 1);
	PhysicsSystem ps; ps.Init(2048, 0, 16384, uint(env("MAXC", 8192)), bpl, of, pf); BodyInterface &bi = ps.GetBodyInterface(); Listener listener; ps.SetContactListener(&listener);
	const float half = 0.5f * tile * float(grid), tile_size = drop ? 2.0f : tile; std::vector<float> top(size_t(grid * grid));
	const float ride = env("RIDE", 0), drift = env("DRIFT", 0);
	const bool reverse = getenv("REVERSE") != nullptr;
	StaticCompoundShapeSettings cs;
	for (int i = 0; i < grid; ++i) for (int k = 0; k < grid; ++k)
	{
		float h = drop ? (i == 0 ? 0.0f : delta) : levels > 0 ? delta * float(int(U(g) * float(levels))) / float(std::max(1, levels - 1)) : delta * U(g); if (drop && k > 0) continue; top[size_t(i * grid + k)] = h;
		}
	for (int t = 0; t < grid * grid; ++t)
	{
		int idx = reverse? grid * grid - t - 1 : t;
		int i = idx / grid, k = idx % grid;
		if (drop && k > 0) continue;
		float h = top[size_t(idx)];
		if (drop) cs.AddShape(Vec3(i == 0 ? -2.0f : 2.0f, h - 0.5f, 0), Quat::sIdentity(), new BoxShape(Vec3(2.0f, 0.5f, 4.0f), 0.05f));
		else cs.AddShape(Vec3(-half + tile * (float(i) + 0.5f), h - 0.5f, -half + tile * (float(k) + 0.5f)), Quat::sIdentity(), new BoxShape(Vec3(0.5f * tile, 0.5f, 0.5f * tile), std::min(0.05f, 0.2f * tile)));
	}
	BodyCreationSettings base(cs.Create().Get(), RVec3::sZero(), Quat::sIdentity(), ride != 0? EMotionType::Kinematic : EMotionType::Static, 0);
	base.mLinearVelocity = Vec3(ride, 0, 0);
	base.mFriction = env("MU", base.mFriction);
	bi.CreateAndAddBody(base, ride != 0? EActivation::Activate : EActivation::DontActivate);
	struct B { BodyID id; float a, b, high; Vec3 start; }; std::vector<B> bodies; const int per_row = std::max(1, int(Sqrt(float(nb)) + 0.999f)); const float spacing = 2.0f * (half - 1.0f) / float(per_row);
	for (int n = 0; n < nb; ++n)
	{
		float a = plate ? 2.0f : drop ? 0.5f : size > 0 ? size : 0.3f + 0.2f * U(g), b = 0.2f; Vec3 p = plate ? Vec3::sZero() : drop ? Vec3(offset, 0, 0) : slide ? Vec3(-half + 1.0f, 0, -half + 1.0f + 1.2f * (float(n) + 0.5f)) : Vec3(-half + 1.0f + spacing * (float(n % per_row) + 0.5f), 0, -half + 1.0f + spacing * (float(n / per_row) + 0.5f));
		float high = 0; if (drop) high = delta; else for (int i = 0; i < grid; ++i) for (int k = 0; k < grid; ++k) { float x = -half + tile * (float(i) + 0.5f), z = -half + tile * (float(k) + 0.5f); if ((slide || std::abs(x - p.GetX()) < a + 0.5f * tile) && std::abs(z - p.GetZ()) < a + 0.5f * tile) high = std::max(high, top[size_t(i * grid + k)]); }
		Ref<Shape> shape = n % 3 == 2 && !plate && !drop ? Ref<Shape>(new CylinderShape(b, a, 0.05f)) : Ref<Shape>(new BoxShape(Vec3(a, b, a), 0.05f));
		p.SetY(high + b + (drop ? drop_height : slide ? 0.0f : 0.001f)); BodyCreationSettings s(shape, RVec3(p), Quat::sIdentity(), EMotionType::Dynamic, 0); s.mAllowSleeping = false; s.mRestitution = 0; s.mLinearDamping = s.mAngularDamping = 0;
		if (slide) { s.mFriction = 0; s.mLinearVelocity = Vec3(3, 0, 0); s.mAllowedDOFs = getenv("LOCK") ? EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ : EAllowedDOFs::All; }
		s.mFriction = env("MU", s.mFriction);
		s.mLinearVelocity += Vec3(ride + drift, 0, 0);
		bodies.push_back({ bi.CreateAndAddBody(s, EActivation::Activate), a, b, high, p });
	}
	(void)tile_size; uint error_bits = 0; long errors = 0, manifolds_end = 0, points_end = 0; double jitter = 0, hop = 0, rebound = -1, deepest = 0, seconds = 0; bool landed = false;
	for (int k = 0; k < steps; ++k)
	{
		long before = listener.added + listener.persisted, points_before = listener.points; auto t0 = std::chrono::steady_clock::now();
		auto error = ps.Update(1.0f / 60, 1, &ta, &js);
		if (error != EPhysicsUpdateError::None) { ++errors; error_bits |= uint(error); }
		if (k >= steps / 2) seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		manifolds_end = listener.added + listener.persisted - before; points_end = listener.points - points_before;
		for (const B &body : bodies)
		{
			Vec3 p = Vec3(bi.GetPosition(body.id)); double clear = double(p.GetY()) - double(body.b) - double(body.high); hop = std::max(hop, clear); deepest = std::min(deepest, clear);
			if (k >= steps - 60) jitter = std::max(jitter, double((bi.GetLinearVelocity(body.id) - Vec3(ride + drift, 0, 0)).Length()));
			if (drop) { if (clear < 1.0e-3) landed = true; else if (landed) rebound = std::max(rebound, clear); }
		}
	}
	double low = 1, high = -1, lost = 0, tilt = 0; for (const B &body : bodies) { Vec3 p = Vec3(bi.GetPosition(body.id)); double clear = double(p.GetY()) - double(body.b) - double(body.high); low = std::min(low, clear); high = std::max(high, clear); lost = std::max(lost, 3.0 + ride + drift - double(bi.GetLinearVelocity(body.id).GetX())); tilt = std::max(tilt, double(ACos(std::clamp((bi.GetRotation(body.id) * Vec3::sAxisY()).GetY(), -1.0f, 1.0f)))); }
	if (drop) printf("drop from %.0f mm on a seam with %.3f mm difference, centre %.2f m over the %s tile: rebound %.3f mm, deepest %.3f mm, final tilt %.5f rad (exact %.5f), end clearance of the centre %.3f mm, manifolds per step %ld, callbacks added %ld removed %ld\n", 1000 * double(drop_height), 1000 * double(delta), double(std::abs(offset)), offset > 0 ? "higher" : "lower", 1000 * std::max(0.0, rebound), 1000 * deepest, tilt, offset > 0 ? 0.0 : std::atan(double(delta) / double(0.5f - offset)), 1000 * low, manifolds_end, long(listener.added), long(listener.removed));
	else if (slide) printf("slide, %d bodies, heights spread over %.3f mm: highest hop %.3f mm, deepest %.3f mm, most speed lost %.4f m/s, callbacks added %ld removed %ld, update errors %ld, %.1f us per step\n", nb, 1000 * double(delta), 1000 * hop, 1000 * deepest, lost, long(listener.added), long(listener.removed), errors, 1.0e6 * seconds / double(steps - steps / 2));
	else printf("rest, %d bodies, heights spread over %.3f mm: manifolds per step %ld, contact points %ld, update errors %ld, clearance %.3f to %.3f mm, deepest ever %.3f mm, jitter %.5f m/s, largest tilt %.5f rad, callbacks added %ld removed %ld, %.1f us per step\n", nb, 1000 * double(delta), manifolds_end, points_end, errors, 1000 * low, 1000 * high, 1000 * deepest, jitter, tilt, long(listener.added), long(listener.removed), 1.0e6 * seconds / double(steps - steps / 2));
	printf("error bits %u\n", error_bits);
}
