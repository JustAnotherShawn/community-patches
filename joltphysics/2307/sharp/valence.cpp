// valence [repeats] : cost of a sharp cast that starts in contact at a vertex with many faces or at a face with many edges.
// A box touches (overlap 1 um) the tip of a cone with <n> sides, the rim of a prism with <n> sides or the tip of a bipyramid, and is cast along the surface.
// Per case: nanoseconds per cast (median of 7 batches), allocations and bytes per cast through Jolt's allocator, and whether the cast hit.
// The patch walks every face at the support vertex, so the time grows with the number of faces there; this measures by how much.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <chrono>
#include <vector>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
using namespace JPH;
static long sAllocations = 0, sBytes = 0; static bool sCount = false;
static void *CountingAllocate(size_t n) { if (sCount) { ++sAllocations; sBytes += long(n); } return malloc(n); }
static void *CountingReallocate(void *p, size_t, size_t n) { if (sCount) { ++sAllocations; sBytes += long(n); } return realloc(p, n); }
static void CountingFree(void *p) { free(p); }
static void *CountingAlignedAllocate(size_t n, size_t a) { if (sCount) { ++sAllocations; sBytes += long(n); } void *p = nullptr; if (posix_memalign(&p, a, n) != 0) return nullptr; return p; }
static void CountingAlignedFree(void *p) { free(p); }
static Ref<Shape> FineHull(const Array<Vec3> &p) { ConvexHullShapeSettings s(p, 0.0f); s.mHullTolerance = 1.0e-6f; return s.Create().Get(); }
int main(int c, char **v)
{
	Allocate = CountingAllocate; Reallocate = CountingReallocate; Free = CountingFree; AlignedAllocate = CountingAlignedAllocate; AlignedFree = CountingAlignedFree;
	Factory::sInstance = new Factory; RegisterTypes(); const int repeats = c > 1 ? atoi(v[1]) : 20000;
	Ref<Shape> box = new BoxShape(Vec3(0.5f, 0.4f, 0.3f), 0.0f);
	printf("%-34s %9s %12s %9s %6s\n", "case", "ns", "allocations", "bytes", "hit");
	for (int kind = 0; kind < 3; ++kind) for (int n : { 8, 16, 17, 32, 64, 128, 250 })
	{
		Array<Vec3> p; const float r = kind == 1 ? 0.5f : 2.0f; // a wide cone so that the tip stays a real vertex with 250 sides
		for (int k = 0; k < n; ++k) { float a = 2 * JPH_PI * float(k) / float(n); p.push_back(Vec3(r * Cos(a), kind == 1 ? -0.3f : 0.0f, r * Sin(a))); if (kind == 1) p.push_back(Vec3(r * Cos(a), 0.3f, r * Sin(a))); }
		if (kind != 1) p.push_back(Vec3(0, 0.6f, 0)); if (kind == 2) p.push_back(Vec3(0, -0.6f, 0));
		Ref<Shape> hull = FineHull(p); const ConvexHullShape *h = static_cast<const ConvexHullShape *>(hull.GetPtr()); Vec3 com = h->GetCenterOfMass();
		// The box sits 1 um into the highest feature: flat on the tip (kinds 0 and 2), or over the rim of the cap with a small tilt (kind 1)
		Mat44 start = kind == 1 ? Mat44::sRotationTranslation(Quat::sRotation(Vec3::sAxisZ(), 0.002f), Vec3(0.5f + 0.5f - 0.01f, 0.3f + 0.4f - 1.0e-6f + 0.002f * 0.5f, 0.03f) - com) : Mat44::sTranslation(Vec3(0.02f, 0.6f + 0.4f - 1.0e-6f, 0.01f) - com);
		ShapeCastSettings settings; std::vector<double> times; long hits = 0, allocations = 0, bytes = 0;
		for (int batch = 0; batch < 8; ++batch)
		{
			sAllocations = sBytes = 0; sCount = true; auto t0 = std::chrono::steady_clock::now(); long batch_hits = 0;
			for (int i = 0; i < repeats; ++i)
			{
				float a = 6.2831853f * float(i % 97) / 97.0f; ShapeCast cast(box, Vec3::sOne(), start, Vec3(Cos(a), -0.0002f, Sin(a)));
				ClosestHitCollisionCollector<CastShapeCollector> collector; CollisionDispatch::sCastShapeVsShapeLocalSpace(cast, settings, hull, Vec3::sOne(), ShapeFilter(), Mat44::sIdentity(), SubShapeIDCreator(), SubShapeIDCreator(), collector);
				batch_hits += collector.HadHit();
			}
			double ns = 1.0e9 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / double(repeats); sCount = false;
			if (batch > 0) times.push_back(ns); hits = batch_hits; allocations = sAllocations; bytes = sBytes;
		}
		std::sort(times.begin(), times.end()); char name[80]; snprintf(name, sizeof(name), "%s, %d sides (%u points)", kind == 0 ? "tip of a cone" : kind == 1 ? "rim of a prism" : "tip of a bipyramid", n, h->GetNumPoints());
		printf("%-34s %9.0f %12.2f %9.0f %6ld\n", name, times[times.size() / 2], double(allocations) / double(repeats), double(bytes) / double(repeats), hits * 100 / repeats);
	}
}
