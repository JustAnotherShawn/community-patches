// polycast [count] [seed] : zero-time shape casts between two sharp convex polyhedra that overlap by 0.5 to 80 micrometres, against an exact reference.
// Additional fixtures include asymmetric thin hulls with a centre of mass that is not zero, so the stored
// points are rounded and faces are not exactly flat; prisms with 12 and 40 sides, so faces have more than 8 edge directions or more than the 32 vertices
// that GetSupportingFace returns; mirrored and stretched shapes; a floor of 200 m, and the reference does not know any topology in advance.
//
// Reference: the shape that the engine works with is the convex hull of the stored (scaled) float points, moved by the float matrix of the cast. In double
// precision the smallest overlap over all facet normals of both exact hulls and all cross products of their edges is the penetration, its direction n
// (from the moving shape to the target) is the contact direction. Facets and edges are found by brute force over all point triples.
// margin = how much more overlap the best direction that differs from n by more than 0.0002 rad has. noise = 4 float steps of the largest coordinate
// (0.5 to 1 micrometre for these shapes, 48 micrometres on the floor of 200 m). Overlaps under the noise are skipped, margins under 0.2 noise are ties (not counted).
//
// Per case three casts along t +- eps n (t a random tangent, eps 0.0002 or 0.002):
//   approach with default settings must hit at fraction 0, departure must not hit, a two-sided deepest query must report n (error under 1e-4)
//   and contact points that are on both shapes (within 5 micrometres, or within the noise where that is larger).
// Poses: "any" = random rotation, "rim" = a face of the mover lies on a face of the target, turned about the normal and tilted by 0, 1e-7, 1e-5 or 1e-3 rad,
// and reaches over the rim of the target face by 1 micrometre to 10 cm. "edge" = the same with a tilt of 0.0001 to 0.3 rad about any axis, so that an edge or a
// corner of the mover meets the rim (crossing edges, an edge that ends just short of the other, a corner beside an edge).
// GAP=1: the shapes do not overlap but are 10 noise to half the tolerance apart (small shapes only). Across a gap g the direction is only defined to noise / g,
// so the casts go in at 8 noise / g and the direction may be off by 3 noise / g. The reference is the exact distance by brute force over all
// vertex / facet and edge / edge pairs, so corner to corner and corner to edge are included. Approach (eps 0.002) must hit, departure must not, a two-sided
// result at fraction 0 must have the closest direction. Classes: gap under 30 noise (first column), larger (third column).
// Fifth check on the two-sided result: the contact is in the right place (the points are on the two contact features, exactly the overlap apart
// along n and not sideways) and the reported depth is the overlap. Families 11 and up are new; FIRST=<i> starts at family i, LAST=<i> ends there.
// EXTRA=<m> adds an extra convex radius to the casts (the reference does not know it: use only for comparing builds, the dump then also has the direction and depth).
// ENV: SHOW=n prints failing cases with the exact floats, DUMP=1 prints one line per case (to compare builds), FAMILY=<i> only one shape pair, TOL=<m>.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/ScaleHelpers.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <random>
#include <vector>
#include <map>
#include <array>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <string>
using namespace JPH;
struct V { double x, y, z; };
static inline V operator+(V a, V b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
static inline V operator-(V a, V b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
static inline V operator*(double s, V a) { return { s * a.x, s * a.y, s * a.z }; }
static inline double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V cross(V a, V b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static inline double len(V a) { return std::sqrt(dot(a, a)); }
static inline V unit(V a) { return (1.0 / len(a)) * a; }
static inline V toV(Vec3 v) { return { double(v.GetX()), double(v.GetY()), double(v.GetZ()) }; }

struct Poly
{
	Ref<Shape> shape; Vec3 scale = Vec3::sOne(); std::vector<V> pts, normals, edges; double size = 0; std::vector<std::array<size_t, 3>> tris, facet_tri; std::vector<std::pair<size_t, size_t>> edge_pairs;
	void Init()
	{
		pts.clear();
		if (shape->GetSubType() == EShapeSubType::Box) { Vec3 h = scale.Abs() * static_cast<const BoxShape *>(shape.GetPtr())->GetHalfExtent(); for (int k = 0; k < 8; ++k) pts.push_back(toV(Vec3(k & 1 ? h.GetX() : -h.GetX(), k & 2 ? h.GetY() : -h.GetY(), k & 4 ? h.GetZ() : -h.GetZ()))); }
		else { const ConvexHullShape *hull = static_cast<const ConvexHullShape *>(shape.GetPtr()); const Vec3 used = ScaleHelpers::IsNotScaled(scale) ? Vec3::sOne() : scale; for (uint i = 0; i < hull->GetNumPoints(); ++i) pts.push_back(toV(used * hull->GetPoint(i))); } // the support function of a hull ignores a scale that is within 1e-4 of one
		for (V p : pts) size = std::max(size, len(p));
		// Facets of the exact hull: every plane through three points that has all points on one side. Edges: pairs of points that are in two different facets
		const size_t n = pts.size(); const double eps = 1.0e-13 * size; std::map<std::pair<size_t, size_t>, int> pair_facet;
		for (size_t i = 0; i < n; ++i) for (size_t j = i + 1; j < n; ++j) for (size_t k = j + 1; k < n; ++k)
		{
			V m = cross(pts[j] - pts[i], pts[k] - pts[i]); double l = len(m); if (l < 1.0e-12 * size * size) continue; m = (1.0 / l) * m;
			bool pos = false, neg = false; for (size_t q = 0; q < n && !(pos && neg); ++q) { double s = dot(pts[q] - pts[i], m); pos |= s > eps; neg |= s < -eps; }
			if (pos && neg) continue; if (pos) m = -1.0 * m; if (n <= 16) tris.push_back({ i, j, k });
			int id = -1; for (size_t f = 0; f < normals.size(); ++f) if (len(normals[f] - m) < 1.0e-10) { id = int(f); break; }
			if (id < 0) { id = int(normals.size()); normals.push_back(m); facet_tri.push_back({ i, j, k }); }
			for (auto pr : { std::make_pair(i, j), std::make_pair(i, k), std::make_pair(j, k) }) { auto it = pair_facet.find(pr); if (it == pair_facet.end()) pair_facet[pr] = id; else if (it->second != id && it->second != -2) { it->second = -2; edge_pairs.push_back(pr); } }
		}
		for (auto pr : edge_pairs) { V e = unit(pts[pr.second] - pts[pr.first]); bool found = false; for (V o : edges) if (len(cross(o, e)) < 1.0e-10) { found = true; break; } if (!found) edges.push_back(e); }
	}
};
static Ref<Shape> Hull(const Array<Vec3> &p) { return ConvexHullShapeSettings(p, 0.0f).Create().Get(); }
static Ref<Shape> FineHull(const Array<Vec3> &p) { ConvexHullShapeSettings s(p, 0.0f); s.mHullTolerance = 1.0e-5f; return s.Create().Get(); } // keeps every point of a ring with many sides
static Ref<Shape> FinePrism(int sides, float r, float h, float phase = 0.0f) { Array<Vec3> p; for (int k = 0; k < sides; ++k) for (int s = 0; s < 2; ++s) p.push_back(Vec3(r * Cos(phase + 2 * JPH_PI * float(k) / float(sides)), s ? h : -h, r * Sin(phase + 2 * JPH_PI * float(k) / float(sides)))); return FineHull(p); }
static Ref<Shape> Cone(int sides, float r, float h0, float h1) { Array<Vec3> p; for (int k = 0; k < sides; ++k) p.push_back(Vec3(r * Cos(2 * JPH_PI * float(k) / float(sides)), h0, r * Sin(2 * JPH_PI * float(k) / float(sides)))); p.push_back(Vec3(0, h1, 0)); return FineHull(p); }
static Ref<Shape> Bipyramid(int sides, float r, float h) { Array<Vec3> p; for (int k = 0; k < sides; ++k) p.push_back(Vec3(r * Cos(2 * JPH_PI * float(k) / float(sides)), 0, r * Sin(2 * JPH_PI * float(k) / float(sides)))); p.push_back(Vec3(0, h, 0)); p.push_back(Vec3(0, -0.7f * h, 0)); return FineHull(p); }
static Ref<Shape> Lens() { Array<Vec3> p; for (int ring = 0; ring < 3; ++ring) for (int k = 0; k < 8 * (ring + 1); ++k) { float rr = 0.5f * float(3 - ring) / 3.0f, a = 2 * JPH_PI * (float(k) + 0.37f * float(ring)) / float(8 * (ring + 1)), y = 0.004f * (1.0f - rr * rr / 0.25f); p.push_back(Vec3(rr * Cos(a), y, rr * Sin(a))); p.push_back(Vec3(rr * Cos(a + 0.2f), -0.7f * y - 0.001f, rr * Sin(a + 0.2f))); } return FineHull(p); }
static Ref<Shape> Needle() { Array<Vec3> p; for (int k = 0; k < 8; ++k) p.push_back(Vec3(k & 1 ? 2.0f : -2.0f, (k & 2 ? 0.005f : -0.005f) * (k & 1 ? 1.0f : 1.3f), k & 4 ? 0.007f : -0.005f)); return FineHull(p); }
static Ref<Shape> Prism(int sides, float r, float h) { Array<Vec3> p; for (int k = 0; k < sides; ++k) for (int s = 0; s < 2; ++s) p.push_back(Vec3(r * Cos(2 * JPH_PI * float(k) / float(sides)), s ? h : -h, r * Sin(2 * JPH_PI * float(k) / float(sides)))); return Hull(p); }
static Ref<Shape> Wedge() { Array<Vec3> p; for (int k = 0; k < 8; ++k) { float x = k & 1 ? 0.5f : -0.5f, z = k & 4 ? 0.3f : -0.3f; p.push_back(Vec3(x, k & 2 ? 0.02f + 0.03f * (x + 0.5f) : -0.02f, z)); } return Hull(p); }
static Ref<Shape> Plate() { Array<Vec3> p; for (int k = 0; k < 8; ++k) { float z = k & 4 ? 0.45f : -0.45f; p.push_back(Vec3((k & 1 ? 0.6f : -0.6f) + 0.2f * z, k & 2 ? 0.011f : -0.01f, z)); } p.push_back(Vec3(0.75f, 0.0f, 0.1f)); return Hull(p); }
static Ref<Shape> Random10(unsigned seed) { std::mt19937 g(seed); std::uniform_real_distribution<float> U(-1, 1); Array<Vec3> p; for (int k = 0; k < 10; ++k) p.push_back(Vec3(0.6f * U(g), 0.4f * U(g), 0.5f * U(g))); return Hull(p); }

// Closest point of triangle abc to p, and closest points of two segments (Ericson, Real-Time Collision Detection 5.1.5 and 5.1.9)
static V ClosestOnTriangle(V p, V a, V b, V c)
{
	V ab = b - a, ac = c - a, ap = p - a; double d1 = dot(ab, ap), d2 = dot(ac, ap); if (d1 <= 0 && d2 <= 0) return a;
	V bp = p - b; double d3 = dot(ab, bp), d4 = dot(ac, bp); if (d3 >= 0 && d4 <= d3) return b;
	double vc = d1 * d4 - d3 * d2; if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + (d1 / (d1 - d3)) * ab;
	V cp = p - c; double d5 = dot(ab, cp), d6 = dot(ac, cp); if (d6 >= 0 && d5 <= d6) return c;
	double vb = d5 * d2 - d1 * d6; if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + (d2 / (d2 - d6)) * ac;
	double va = d3 * d6 - d5 * d4; if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) return b + ((d4 - d3) / ((d4 - d3) + (d5 - d6))) * (c - b);
	double den = 1.0 / (va + vb + vc); return a + (vb * den) * ab + (vc * den) * ac;
}
static void ClosestSegments(V p1, V q1, V p2, V q2, V &c1, V &c2)
{
	V d1 = q1 - p1, d2 = q2 - p2, rr = p1 - p2; double a = dot(d1, d1), e = dot(d2, d2), f = dot(d2, rr), ss, tt, cc = dot(d1, rr), b = dot(d1, d2), den = a * e - b * b;
	ss = den > 1.0e-30 ? std::min(1.0, std::max(0.0, (b * f - cc * e) / den)) : 0.0; tt = (b * ss + f) / e;
	if (tt < 0) { tt = 0; ss = std::min(1.0, std::max(0.0, -cc / a)); } else if (tt > 1) { tt = 1; ss = std::min(1.0, std::max(0.0, (b - cc) / a)); }
	c1 = p1 + ss * d1; c2 = p2 + tt * d2;
}
// Exact distance of two separated hulls by brute force over all vertex / facet and edge / edge pairs (small shapes only)
static double Distance(const std::vector<V> &wa, const Poly &a, const Poly &b, V &pa, V &pb)
{
	double best = 1e300; auto take = [&](V x, V y) { double d = len(y - x); if (d < best) { best = d; pa = x; pb = y; } };
	for (V p : wa) for (auto &t : b.tris) take(p, ClosestOnTriangle(p, b.pts[t[0]], b.pts[t[1]], b.pts[t[2]]));
	for (V p : b.pts) for (auto &t : a.tris) take(ClosestOnTriangle(p, wa[t[0]], wa[t[1]], wa[t[2]]), p);
	for (auto &e : a.edge_pairs) for (auto &g : b.edge_pairs) { V c1, c2; ClosestSegments(wa[e.first], wa[e.second], b.pts[g.first], b.pts[g.second], c1, c2); take(c1, c2); }
	return best;
}
struct Sat { double h; V n; double margin; };
// Smallest overlap of the mover (world points wa, facet normals an, edges ae already in world space) and the target over all candidate directions
static Sat Reference(const std::vector<V> &wa, const std::vector<V> &an, const std::vector<V> &ae, const Poly &b, std::vector<std::pair<double, V>> &all)
{
	all.clear();
	auto test = [&](V d, bool both) { double maxa = -1e300, mina = 1e300, maxb = -1e300, minb = 1e300; for (V p : wa) { double s = dot(p, d); maxa = std::max(maxa, s); mina = std::min(mina, s); } for (V p : b.pts) { double s = dot(p, d); maxb = std::max(maxb, s); minb = std::min(minb, s); }
		all.push_back({ maxa - minb, d }); if (both) all.push_back({ maxb - mina, -1.0 * d }); };
	for (V d : an) test(d, false);
	for (V d : b.normals) test(-1.0 * d, false);
	for (V u : ae) for (V w : b.edges) { V d = cross(u, w); double l = len(d); if (l > 1.0e-9) test((1.0 / l) * d, true); }
	Sat r { 1e300, { 0, 0, 0 }, 1e300 }; for (auto &c : all) if (c.first < r.h) { r.h = c.first; r.n = c.second; }
	for (auto &c : all) if (len(cross(c.second, r.n)) > 2.0e-4 || dot(c.second, r.n) < 0) r.margin = std::min(r.margin, c.first - r.h);
	return r;
}

int main(int c, char **v)
{
	RegisterDefaultAllocator(); Factory::sInstance = new Factory; RegisterTypes(); long N = c > 1 ? atol(v[1]) : 400; unsigned seed = c > 2 ? unsigned(atol(v[2])) : 1; int show = getenv("SHOW") ? atoi(getenv("SHOW")) : 0;
	const long only_case = getenv("CASE") ? atol(getenv("CASE")) : -1; const int only_pose = getenv("POSE") ? atoi(getenv("POSE")) : -1; const bool dump = getenv("DUMP") != nullptr, gap_mode = getenv("GAP") != nullptr; const int only = getenv("FAMILY") ? atoi(getenv("FAMILY")) : -1; const float tol = getenv("TOL") ? float(atof(getenv("TOL"))) : 1.0e-4f;
	struct Family { const char *name; Poly a, b; }; std::vector<Family> fam;
	auto add = [&](const char *name, Ref<Shape> sa, Vec3 ka, Ref<Shape> sb, Vec3 kb) { Family f; f.name = name; f.a.shape = sa; f.a.scale = ka; f.b.shape = sb; f.b.scale = kb; fam.push_back(f); };
	Ref<Shape> box_small = new BoxShape(Vec3(0.5f, 0.4f, 0.3f), 0.0f), box_big = new BoxShape(Vec3(1.0f, 0.8f, 1.2f), 0.0f), wedge = Wedge(), plate = Plate(), p12 = Prism(12, 0.5f, 0.3f), p40 = Prism(40, 0.5f, 0.3f), r1 = Random10(11), r2 = Random10(12);
	add("box on box", box_small, Vec3::sOne(), box_big, Vec3::sOne());
	add("wedge on box", wedge, Vec3::sOne(), box_big, Vec3::sOne());
	add("box on wedge", box_small, Vec3::sOne(), wedge, Vec3::sOne());
	add("wedge on plate", wedge, Vec3::sOne(), plate, Vec3::sOne());
	add("prism 12 on prism 12", p12, Vec3::sOne(), p12, Vec3::sOne());
	add("prism 40 on box", p40, Vec3::sOne(), box_big, Vec3::sOne());
	add("box on prism 40", box_small, Vec3::sOne(), p40, Vec3::sOne());
	add("random on random", r1, Vec3::sOne(), r2, Vec3::sOne());
	add("mirrored wedge on stretched box", wedge, Vec3(-1.0f, 1.3f, 0.7f), box_big, Vec3(1.5f, -0.5f, 1.0f));
	add("mirrored random on mirrored plate", r1, Vec3(1.0f, -1.0f, 1.0f), plate, Vec3(-2.0f, 1.0f, 1.0f));
	add("box on floor of 200 m", box_small, Vec3::sOne(), new BoxShape(Vec3(100.0f, 1.0f, 100.0f), 0.0f), Vec3::sOne());
	// Vertices with many faces, wide faces, almost flat and very long hulls, scales on both sides of the point where a hull ignores them
	Ref<Shape> cone = Cone(100, 0.5f, -0.3f, 0.4f), bip = Bipyramid(60, 0.5f, 0.3f), lens = Lens(), needle = Needle(), p16 = FinePrism(16, 0.5f, 0.3f), p17 = FinePrism(17, 0.5f, 0.3f, 0.3f), p100 = FinePrism(100, 0.5f, 0.3f, 0.1f), p40b = FinePrism(40, 0.5f, 0.3f, 1.234f);
	add("box on cone 100", box_small, Vec3::sOne(), cone, Vec3::sOne());
	add("cone 100 on box", cone, Vec3::sOne(), box_big, Vec3::sOne());
	add("cone 100 on bipyramid 60", cone, Vec3::sOne(), bip, Vec3::sOne());
	add("bipyramid 60 on prism 12", bip, Vec3::sOne(), p12, Vec3::sOne());
	add("lens on box", lens, Vec3::sOne(), box_big, Vec3::sOne());
	add("box on lens", box_small, Vec3::sOne(), lens, Vec3::sOne());
	add("lens on lens", lens, Vec3::sOne(), lens, Vec3::sOne());
	add("needle on box", needle, Vec3::sOne(), box_big, Vec3::sOne());
	add("wedge on needle", wedge, Vec3::sOne(), needle, Vec3::sOne());
	add("prism 16 on prism 17", p16, Vec3::sOne(), p17, Vec3::sOne());
	add("prism 17 on prism 16", p17, Vec3::sOne(), p16, Vec3::sOne());
	add("box on prism 100", box_small, Vec3::sOne(), p100, Vec3::sOne());
	add("prism 100 on prism 40 (turned)", p100, Vec3::sOne(), p40b, Vec3::sOne());
	add("box on prism 40, scale 1.00005", box_small, Vec3::sOne(), p40, Vec3(1.00005f, 1.0f, 1.0f));
	add("box on prism 40, scale 1.00015", box_small, Vec3::sOne(), p40, Vec3(1.00015f, 1.0f, 1.0f));
	add("prism 40 scale 0.9999 on box", p40, Vec3(0.9999f, 1.0f, 1.00009f), box_big, Vec3::sOne());
	add("mirrored prism 40 on mirrored cone", p40, Vec3(-1.0f, 1.0f, 1.0f), cone, Vec3(1.0f, 1.0f, -1.0f));
	add("stretched cone on box", cone, Vec3(3.0f, 0.2f, 1.0f), box_big, Vec3::sOne());
	for (Family &f : fam) { f.a.Init(); f.b.Init(); }
	const float extra_radius = getenv("EXTRA") ? float(atof(getenv("EXTRA"))) : 0.0f; const int first_family = getenv("FIRST") ? atoi(getenv("FIRST")) : 0; const int last_family = getenv("LAST") ? atoi(getenv("LAST")) : 1000;
	if (!dump) printf("%-34s %-4s %7s %7s %6s | %-22s | %-22s | %-22s\n", "shapes", "pose", "cases", "ties", "", "margin 0.2 to 2 noise", "margin 2 to 10 noise", "margin over 10 noise");
	std::vector<std::pair<double, V>> all;
	static const char *pose_name[] = { "any", "rim", "edge" };
	for (size_t fi = 0; fi < fam.size(); ++fi) for (int pose = 0; pose < 3; ++pose)
	{
		if ((only >= 0 && int(fi) != only) || (only_pose >= 0 && pose != only_pose) || int(fi) < first_family || int(fi) > last_family) continue;
		Family &f = fam[fi]; if (tol != 1.0e-4f && f.b.size > 50) continue; if (gap_mode && (f.a.pts.size() > 16 || f.b.pts.size() > 16)) continue; std::mt19937 g(seed + 977u * unsigned(fi) + 31u * unsigned(pose)); std::uniform_real_distribution<float> U(0, 1);
		long cases = 0, ties = 0, stratum_n[3] = { 0, 0, 0 }, missed[3] = { 0, 0, 0 }, extra[3] = { 0, 0, 0 }, wrong[3] = { 0, 0, 0 }, points[3] = { 0, 0, 0 }, place[3] = { 0, 0, 0 }, tries = 0;
		for (long i = 0; i < N && tries < 40 * N; ++tries)
		{
			// Rotation
			Quat q;
			V fb { 0, 0, 0 }; float w = 0;
			if (pose == 0) q = Quat::sRandom(g);
			else
			{
				V fa = f.a.normals[size_t(U(g) * float(f.a.normals.size())) % f.a.normals.size()]; fb = f.b.normals[size_t(U(g) * float(f.b.normals.size())) % f.b.normals.size()];
				Vec3 from(float(fa.x), float(fa.y), float(fa.z)), to(float(-fb.x), float(-fb.y), float(-fb.z)); from = from.Normalized(); to = to.Normalized();
				static const float tilts[] = { 0.0f, 1.0e-7f, 1.0e-5f, 1.0e-3f }; float tilt = pose == 2 ? std::pow(10.0f, -4.0f + 3.5f * U(g)) : tilts[tries % 4];
				q = Quat::sRotation(to, 6.2831853f * U(g)) * Quat::sFromTo(from, to); if (tilt > 0) q = Quat::sRotation(Quat::sRotation(to, 6.2831853f * U(g)) * to.GetNormalizedPerpendicular(), tilt) * q; q = q.Normalized();
				w = pose == 2 ? std::pow(10.0f, -6.0f + 4.0f * U(g)) : std::pow(10.0f, -6.0f + 5.0f * U(g));
			}
			Mat44 m = Mat44::sRotation(q); V rx = toV(m.GetAxisX()), ry = toV(m.GetAxisY()), rz = toV(m.GetAxisZ());
			auto rot = [&](V p) { return p.x * rx + p.y * ry + p.z * rz; };
			std::vector<V> an, ae, ra; for (V e : f.a.edges) ae.push_back(rot(e)); for (V p : f.a.pts) ra.push_back(rot(p));
			// The float matrix is not exactly a rotation, so the normal of a moved facet is the cross product of its moved edges, not the moved normal
			for (size_t k = 0; k < f.a.normals.size(); ++k) { const auto &tr = f.a.facet_tri[k]; V nn = unit(cross(ra[tr[1]] - ra[tr[0]], ra[tr[2]] - ra[tr[0]])); an.push_back(dot(nn, rot(f.a.normals[k])) < 0 ? -1.0 * nn : nn); }
			// Start position
			Vec3 t;
			if (pose == 0) { Vec3 u = Vec3::sRandom(g); t = float(0.5 * (f.a.size + f.b.size)) * U(g) * u; }
			else
			{
				// A point of the rim of the target face, the mover reaches back over it by w
				Vec3 nb(float(fb.x), float(fb.y), float(fb.z)); Vec3 l = Quat::sRotation(nb, 6.2831853f * U(g)) * nb.GetNormalizedPerpendicular(); V lv = toV(l);
				double top = -1e300; for (V p : f.b.pts) top = std::max(top, dot(p, fb)); double far = -1e300; V rim { 0, 0, 0 }; for (V p : f.b.pts) if (dot(p, fb) > top - 1.0e-6 && dot(p, lv) > far) { far = dot(p, lv); rim = p; }
				double low = -1e300; for (V p : ra) low = std::max(low, dot(p, -1.0 * fb)); double back = -1e300; for (V p : ra) if (dot(p, -1.0 * fb) > low - 1.0e-6) back = std::max(back, dot(p, -1.0 * lv));
				V start = rim + (back - double(w)) * lv + low * fb; t = Vec3(float(start.x), float(start.y), float(start.z));
			}
			// Slide along the reference direction until the overlap is delta
			const double delta = std::pow(10.0, -6.5 + 2.4 * double(U(g))) * (f.b.size > 50 ? 20.0 : 1.0); Sat s { 0, { 0, 0, 0 }, 0 }; std::vector<V> wa(ra.size()); bool ok = false;
			for (int it = 0; it < 10; ++it)
			{
				V tv = toV(t); for (size_t k = 0; k < ra.size(); ++k) wa[k] = ra[k] + tv;
				s = Reference(wa, an, ae, f.b, all);
				if (gap_mode)
				{
					// Leave a gap of delta: first by the separating direction, then by the exact distance
					if (s.h > -0.3 * delta) { V step = (-delta - s.h) * s.n; t += Vec3(float(step.x), float(step.y), float(step.z)); continue; }
					V pa, pb; double d = Distance(wa, f.a, f.b, pa, pb); s.n = unit(pb - pa); s.h = d; s.margin = 1e300;
					if (d > 0.7 * delta && d < 1.4 * delta) { ok = true; break; }
					V step = (d - delta) * s.n; t += Vec3(float(step.x), float(step.y), float(step.z)); continue;
				}
				if (s.h > 0.5 * delta && s.h < 1.5 * delta) { ok = true; break; }
				V step = (delta - s.h) * s.n; t += Vec3(float(step.x), float(step.y), float(step.z));
			}
			// noise = what one float step of the largest coordinate is worth (the same measure as in the patch). An overlap under it does not exist for the engine
			double coord = 0; for (V p : wa) coord = std::max(coord, std::max(std::abs(p.x), std::max(std::abs(p.y), std::abs(p.z)))); for (V p : f.b.pts) coord = std::max(coord, std::max(std::abs(p.x), std::max(std::abs(p.y), std::abs(p.z))));
			const double noise = 4.0 * double(FLT_EPSILON) * coord;
			if (!ok || s.h < (gap_mode ? 10.0 : 1.0) * noise || s.h > (gap_mode ? 0.5 : 0.9) * double(tol)) continue;
			if (gap_mode) s.margin = s.h < 30.0 * noise ? noise : 100.0 * noise;
			// Across a gap g a sideways error of one noise turns the direction by noise / g, so nothing finer than that can be asked
			const double dir_tol = gap_mode ? std::max(1.0e-4, 3.0 * noise / s.h) : 1.0e-4;
			++cases; if (s.margin < 0.2 * noise) { ++ties; ++i; continue; }
			const int st = s.margin < 2.0 * noise ? 0 : s.margin < 10.0 * noise ? 1 : 2; ++stratum_n[st]; ++i;
			m.SetTranslation(t);
			// Glancing directions
			V tang = unit(cross(s.n, std::abs(s.n.x) < 0.7 ? V { 1, 0, 0 } : V { 0, 1, 0 })), tang2 = cross(s.n, tang); double phi = 6.2831853 * double(U(g)); V tg = std::cos(phi) * tang + std::sin(phi) * tang2;
			if (only_case >= 0 && i != only_case) continue;
			const double eps = gap_mode ? std::max(2.0e-3, 8.0 * noise / s.h) : tries % 2 ? 2.0e-4 : 2.0e-3; bool bad_missed = false, bad_extra = false, bad_wrong = false, bad_points = false, bad_place = false; Vec3 got = Vec3::sZero(); double got_depth = 0, got_side = 0;
			for (int away = 0; away < 2; ++away)
			{
				V dv = tg + (away ? -eps : eps) * s.n; Vec3 dir(float(dv.x), float(dv.y), float(dv.z));
				ShapeCast cast(f.a.shape, f.a.scale, m, dir); ShapeCastSettings d1; d1.mCollisionTolerance = tol; d1.mExtraConvexRadius = extra_radius; ClosestHitCollisionCollector<CastShapeCollector> c1;
				CollisionDispatch::sCastShapeVsShapeWorldSpace(cast, d1, f.b.shape, f.b.scale, ShapeFilter(), Mat44::sIdentity(), SubShapeIDCreator(), SubShapeIDCreator(), c1);
				if (!away && !(c1.HadHit() && (gap_mode || c1.mHit.mFraction == 0.0f))) bad_missed = true;
				if (away && c1.HadHit()) bad_extra = true;
				if (away) continue;
				ShapeCastSettings d2; d2.mCollisionTolerance = tol; d2.mExtraConvexRadius = extra_radius; d2.mBackFaceModeConvex = EBackFaceMode::CollideWithBackFaces; d2.mReturnDeepestPoint = true; ClosestHitCollisionCollector<CastShapeCollector> c2;
				CollisionDispatch::sCastShapeVsShapeWorldSpace(cast, d2, f.b.shape, f.b.scale, ShapeFilter(), Mat44::sIdentity(), SubShapeIDCreator(), SubShapeIDCreator(), c2);
				if (gap_mode && c2.HadHit() && c2.mHit.mFraction != 0.0f) continue;
				if (!c2.HadHit() || c2.mHit.mFraction != 0.0f) { bad_wrong = true; continue; }
				got = c2.mHit.mPenetrationAxis.Normalized(); if (len(toV(got) - s.n) > dir_tol) bad_wrong = true;
				// The points must be on the shapes: not outside any facet plane by more than 5 um, and not deeper inside than the overlap + 5 um
				V p1 = toV(c2.mHit.mContactPointOn1), p2 = toV(c2.mHit.mContactPointOn2); double out1 = -1e300, out2 = -1e300;
				for (V d : an) { double mx = -1e300; for (V p : wa) mx = std::max(mx, dot(p, d)); out1 = std::max(out1, dot(p1, d) - mx); }
				for (V d : f.b.normals) { double mx = -1e300; for (V p : f.b.pts) mx = std::max(mx, dot(p, d)); out2 = std::max(out2, dot(p2, d) - mx); }
				const double ptol = std::max(5.0e-6, noise); if (out1 > ptol || out2 > ptol || out1 < -s.h - ptol || out2 < -s.h - ptol) bad_points = true;
				// The place of the contact (only judged when the direction is right): point 1 is on the part of the mover that is furthest along n, point 2 on the part of
				// the target that is furthest against it, and they are exactly h apart along n with nothing sideways. That is the common point of the two contact features.
				// The reported depth must be h as well: the collector ranks hits that start in contact by it.
				if (!bad_wrong && !gap_mode)
				{
					double max1 = -1e300, min2 = 1e300; for (V q : wa) max1 = std::max(max1, dot(q, s.n)); for (V q : f.b.pts) min2 = std::min(min2, dot(q, s.n));
					V sep = p1 - p2; double along = dot(sep, s.n); got_side = len(sep - along * s.n); got_depth = double(c2.mHit.mPenetrationDepth);
					if (std::abs(dot(p1, s.n) - max1) > ptol || std::abs(dot(p2, s.n) - min2) > ptol || std::abs(along - s.h) > ptol || got_side > ptol || std::abs(got_depth - s.h) > ptol) bad_place = true;
				}
			}
			missed[st] += bad_missed; extra[st] += bad_extra; wrong[st] += bad_wrong; points[st] += bad_points; place[st] += bad_place;
			if (dump) printf("%zu %d %ld %d %d%d%d%d%d %.3f %.3f%s\n", fi, pose, i, st, int(bad_missed), int(bad_extra), int(bad_wrong), int(bad_points), int(bad_place), 1e6 * s.h, 1e6 * s.margin, extra_radius > 0 ? (std::string(" ") + std::to_string(got.GetX()) + " " + std::to_string(got.GetY()) + " " + std::to_string(got.GetZ()) + " " + std::to_string(got_depth)).c_str() : "");
			if ((bad_missed || bad_extra || bad_wrong || bad_points || bad_place) && show-- > 0)
			{
				if (bad_place) printf("  [contact in the wrong place: reported depth %.3f um, points %.3f um apart sideways] ", 1e6 * got_depth, 1e6 * got_side);
				printf("  %s, %s, case %ld: overlap %.4f um along (%.9f %.9f %.9f), margin %.4f um, eps %g: %s%s%s%s, engine direction (%.9f %.9f %.9f)\n    rotation %a %a %a %a  translation %a %a %a  tangent %.9g %.9g %.9g\n", f.name, pose_name[pose], i, 1e6 * s.h, s.n.x, s.n.y, s.n.z, 1e6 * s.margin, eps,
					bad_missed ? "approach missed " : "", bad_extra ? "departure hit " : "", bad_wrong ? "direction wrong " : "", bad_points ? "points off " : "", (double)got.GetX(), (double)got.GetY(), (double)got.GetZ(),
					(double)q.GetX(), (double)q.GetY(), (double)q.GetZ(), (double)q.GetW(), (double)t.GetX(), (double)t.GetY(), (double)t.GetZ(), tg.x, tg.y, tg.z);
			}
		}
		if (!dump)
		{
			printf("%-34s %-4s %7ld %7ld %6s |", f.name, pose_name[pose], cases, ties, "");
			for (int st = 0; st < 3; ++st) printf(" n %5ld: %4ld %4ld %4ld %4ld %4ld |", stratum_n[st], missed[st], extra[st], wrong[st], points[st], place[st]);
			printf("\n"); fflush(stdout);
		}
	}
	if (!dump) printf("per margin class: cases, then approach missed / departure hit / two-sided direction wrong / points not on the shapes / contact in the wrong place or wrong depth\n");
}
