// Two-target closest-hit check with a separate projection reference adapted from polycast.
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

// A long ridge from the top of a shallow pyramid to one isolated base vertex.
// The positive Z arc contributes many incident faces but none carries this ridge.
static int run() {
 Ref<Shape> box=new BoxShape(Vec3(.25f,.25f,.25f),0);
 int bad=0;
 for(int sides : {96}) for(float w : {.125f}) for(float h:{.005f}) {
  Array<Vec3> pts;
  for(int j=0;j<=sides;++j){float a=-1.56f+3.12f*float(j)/float(sides);pts.push_back(Vec3(w*Sin(a),-h,.3f+.10f*Cos(a)));}
  pts.push_back(Vec3(0,-h,-.937271f));pts.push_back(Vec3::sZero());
  ConvexHullShapeSettings hs(pts,0.0f); hs.mHullTolerance=1.e-6f;
  auto res=hs.Create(); if(res.HasError()){printf("build_error\n");return 2;}
  Ref<Shape> hull=res.Get();const auto *p=static_cast<const ConvexHullShape*>(hull.GetPtr());
  uint tip=0,tail=0;
  for(uint i=1;i<p->GetNumPoints();++i){
    if(p->GetPoint(i).GetY()>p->GetPoint(tip).GetY())tip=i;
    if(p->GetPoint(i).GetZ()<p->GetPoint(tail).GetZ())tail=i;
  }
  DVec3 a(p->GetPoint(tip)),b(p->GetPoint(tail));
  for(float theta:{.45789f}) {
  Mat44 m=Mat44::sRotationY(theta);
  DVec3 n=(b-a).Cross(DVec3(m.GetAxisX())).Normalized();
  if(n.GetY()<0)n=-n;
  double high=a.Dot(n);
  for(uint k=0;k<p->GetNumPoints();++k)if(DVec3(p->GetPoint(k)).Dot(n)>high+1.e-10){high=1.e100;break;}
  if(high>1.e99)continue;
  for(float t:{.5f})for(float um:{.75f}){
    DVec3 edge=a+(b-a)*double(t);
    const DVec3 shift=(DVec3(m.GetAxisZ())-DVec3(m.GetAxisY()))*.25;
    Vec3 center=Vec3(edge-shift-n*(double(um)*1.e-6)); m.SetTranslation(center);
    DVec3 corner=DVec3(center)+shift;
    double depth=high-n.Dot(corner);
    DVec3 witness=corner+depth*n;
    if((witness-edge).Length()>1.e-6 || depth<=0)return 4;
    ShapeCast cast(box,Vec3::sOne(),m,Vec3(1,0,0)-.002f*Vec3(n));
    ShapeCastSettings st;st.mReturnDeepestPoint=true;st.mBackFaceModeConvex=EBackFaceMode::CollideWithBackFaces;
    // Independently project both point clouds on all face and edge-pair axes.
    Poly A,B; A.shape=box; B.shape=hull; A.Init(); B.Init();
    std::vector<V> ptsA, axesA, edgesA;
    auto rot=[&](V p){return p.x*toV(m.GetAxisX())+p.y*toV(m.GetAxisY())+p.z*toV(m.GetAxisZ());};
    for (V pt:A.pts)ptsA.push_back(rot(pt)+toV(center));
    for (V v:A.normals)axesA.push_back(unit(rot(v)));
    for (V e:A.edges)edgesA.push_back(unit(rot(e)));
    std::vector<std::pair<double,V>> all;
    Sat sat=Reference(ptsA,axesA,edgesA,B,all);
    printf("axes %zu, projection %.8f um, SAT %.8f um\n",all.size(),1e6*depth,1e6*sat.h);
    if(std::abs(sat.h-depth)>1.e-10)return 96;
    Ref<Shape> floor=new BoxShape(Vec3(2,.125f,2),0.f);
    const float floorY=float(corner.GetY()+0.5e-6-.125);
    const double floorDepth=1.e6*(double(floorY)+.125-corner.GetY());
    if(!(floorDepth>0.47 && floorDepth<.53 && floorDepth<1.e6*sat.h))return 95;
    printf("floor reference %.8f um\n",floorDepth);
    Mat44 base=Mat44::sTranslation(Vec3(0,floorY,0));
    for(int k=0;k<4;++k){
      ClosestHitCollisionCollector<CastShapeCollector> col;
      auto add=[&](bool plane){
        CollisionDispatch::sCastShapeVsShapeWorldSpace(cast,st,plane?floor:hull,Vec3::sOne(),ShapeFilter(),plane?base:Mat44::sIdentity(),SubShapeIDCreator(),SubShapeIDCreator().PushID(plane?1:0,1),col);
      };
      add(k&1); if (k>=2)add(!(k&1));
      if(!col.HadHit() || col.mHit.mFraction!=0.0f)return 99;
      bool floorWon=(col.mHit.mSubShapeID2.GetValue()&1)!=0;
      printf("mode %d winner %s depth %.8f um\n",k,floorWon?"floor":"ridge",1.e6*col.mHit.mPenetrationDepth);
      if (k<2 && floorWon!=(k==1))return 98;
      if (k>=2 && floorWon)++bad;
    }
   }
  }
 }
 printf("wrong winner %d of 2\n",bad); return bad;
}
int main(){RegisterDefaultAllocator(); Factory::sInstance=new Factory;RegisterTypes();int rc=run();UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;return rc;}
