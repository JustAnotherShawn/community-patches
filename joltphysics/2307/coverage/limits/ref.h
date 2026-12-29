// Independent reference. No Jolt code, no GJK/EPA.
// Signed penetration of convex A and B: D = min over unit n of H(n), H(n) = max_{a in A, b in B} (a-b).n
// D > 0: depth, D < 0: minus the distance. Two unrelated methods:
//  * certify(): branch and bound on the sphere of directions. For any support point w of A-B, H(n) >= w.n for all n,
//    so a cell gives a proven lower bound. Works for every convex shape given only its support function.
//  * sat(): exact feature enumeration for polyhedra (+ radius): face normals, edge x edge, and vertex/edge/face distances.
#pragma once
#include <cmath>
#include <vector>
#include <array>
#include <algorithm>
#include <queue>
#include <cfloat>
namespace ref {
struct D3 { double x=0,y=0,z=0; };
inline D3 operator+(D3 a,D3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline D3 operator-(D3 a,D3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline D3 operator-(D3 a){return {-a.x,-a.y,-a.z};}
inline D3 operator*(double s,D3 a){return {s*a.x,s*a.y,s*a.z};}
inline double dot(D3 a,D3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline D3 cross(D3 a,D3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline double len(D3 a){return std::sqrt(dot(a,a));}
inline D3 unit(D3 a){double l=len(a);return l>0?(1/l)*a:D3{0,0,0};}

// Convex body: hull(points) + disc(s) + ball(r), in a frame given by columns X,Y,Z and position P.
// Discs lie in the local XZ plane (cylinders and tapered cylinders have their axis along Y).
struct Disc { double y, r; };
struct Body {
  std::vector<D3> pts; std::vector<Disc> discs; double ball=0;
  D3 X{1,0,0},Y{0,1,0},Z{0,0,1},P{};
  std::vector<std::array<int,2>> edges; std::vector<std::array<int,3>> faces; // features for sat()
  D3 world(D3 v) const { return P+v.x*X+v.y*Y+v.z*Z; }
  // Support point in world space for (not necessarily unit) direction n
  D3 support(D3 n) const {
    D3 l{dot(n,X),dot(n,Y),dot(n,Z)}; double best=-DBL_MAX; D3 b{};
    for(const D3&p:pts){double d=dot(p,l);if(d>best){best=d;b=p;}}
    if(!discs.empty()){ double h=std::hypot(l.x,l.z); for(const Disc&c:discs){double d=c.y*l.y+c.r*h; if(d>best){best=d;b=h>0?D3{c.r*l.x/h,c.y,c.r*l.z/h}:D3{c.r,c.y,0};}} }
    if(ball>0) { D3 u=unit(l); b=b+ball*u; }
    return world(b);
  }
  bool poly() const {return discs.empty();}
};
struct Diff { const Body&a; const Body&b; D3 shift{}; // body A - (B + shift)
  D3 support(D3 n) const {return a.support(n)-b.support(-n)-shift;}
  double H(D3 n) const {return dot(support(n),n);} };

struct Cert { double lo, hi; D3 n; int evals; };
// stop when hi-lo<=tol, or when the sign question against 'level' is settled if useLevel
template <class M> inline Cert certifyT(const M&m,double tol,int cap=60000,const D3*seed=nullptr,double level=-DBL_MAX) {
  struct Cell { double lo; D3 a,b,c; bool operator<(const Cell&o)const{return lo>o.lo;} };
  Cert r{-DBL_MAX,DBL_MAX,{},0};
  auto probe=[&](D3 n){D3 w=m.support(n);double h=dot(w,n);++r.evals;if(h<r.hi){r.hi=h;r.n=n;}return w;};
  // w itself is a direction worth trying: for the nearest boundary point w is parallel to n
  auto polish=[&](D3 n){for(int i=0;i<30;++i){double before=r.hi;D3 w=probe(n);double l=len(w);if(l<1e-30)break;n=(1/l)*((dot(w,n)<0?-1.0:1.0)*w);if(i>2&&r.hi>=before)break;}};
  if(seed) probe(*seed);
  std::priority_queue<Cell> q;
  auto add=[&](D3 a,D3 b,D3 c){
    D3 n=unit(a+b+c); D3 w=probe(n);
    double cd=std::min({dot(n,a),dot(n,b),dot(n,c)}); cd=std::clamp(cd,-1.0,1.0);
    // sine from the chord, accurate for tiny cells
    double ch=std::max({len(a-n),len(b-n),len(c-n)}); double sd=ch*std::sqrt(std::max(0.0,1-ch*ch/4)); cd=1-ch*ch/2;
    double h=dot(w,n), t=len(w-h*n), lo;
    double L=std::hypot(h,t);
    lo = (h<=-L*cd) ? -L : h*cd-t*sd;
    q.push({lo,a,b,c});
  };
  const D3 v[6]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
  for(int i=0;i<2;++i)for(int j=2;j<4;++j)for(int k=4;k<6;++k){
    D3 a=v[i],b=v[j],c=v[k],ab=unit(a+b),bc=unit(b+c),ca=unit(c+a);
    add(a,ab,ca);add(ab,b,bc);add(ca,bc,c);add(ab,bc,ca);
  }
  polish(r.n);
  double lastPolish=r.hi;
  while(!q.empty()){
    Cell c=q.top(); r.lo=std::min(c.lo,r.hi);
    if(r.hi-c.lo<=tol||r.evals>cap) break;
    if(r.hi<=level||(c.lo>level&&level>-DBL_MAX)) break;
    q.pop();
    D3 ab=unit(c.a+c.b),bc=unit(c.b+c.c),ca=unit(c.c+c.a);
    add(c.a,ab,ca);add(ab,c.b,bc);add(ca,bc,c.c);add(ab,bc,ca);
    if(r.hi<lastPolish-tol){polish(r.n);lastPolish=r.hi;}
  }
  return r;
}

inline Cert certify(const Diff&m,double tol,int cap=60000,const D3*seed=nullptr,double level=-DBL_MAX){return certifyT(m,tol,cap,seed,level);}
inline double segseg(D3 p1,D3 q1,D3 p2,D3 q2){ // squared distance
  D3 d1=q1-p1,d2=q2-p2,r=p1-p2;double a=dot(d1,d1),e=dot(d2,d2),f=dot(d2,r),s,t;
  if(a<=0&&e<=0) return dot(r,r);
  if(a<=0){s=0;t=std::clamp(f/e,0.,1.);} else {double c=dot(d1,r); if(e<=0){t=0;s=std::clamp(-c/a,0.,1.);} else {
    double b=dot(d1,d2),den=a*e-b*b; s=den>1e-14*a*e?std::clamp((b*f-c*e)/den,0.,1.):0; t=(b*s+f)/e;
    if(t<0){t=0;s=std::clamp(-c/a,0.,1.);} else if(t>1){t=1;s=std::clamp((b-c)/a,0.,1.);} } }
  D3 v=(p1+s*d1)-(p2+t*d2); double best=dot(v,v);
  // also all end point projections, guards the parallel case
  auto ps=[&](D3 p,D3 a0,D3 b0){D3 d=b0-a0;double l=dot(d,d);double k=l>0?std::clamp(dot(p-a0,d)/l,0.,1.):0;D3 w=p-(a0+k*d);best=std::min(best,dot(w,w));};
  ps(p1,p2,q2);ps(q1,p2,q2);ps(p2,p1,q1);ps(q2,p1,q1); return best; }
inline double pttri(D3 p,D3 a,D3 b,D3 c){ // squared distance when p projects inside, else huge
  D3 n=cross(b-a,c-a);double nn=dot(n,n);if(nn<=0)return DBL_MAX;
  double e=-1e-9*nn; // accept points on the shared diagonal of two face triangles despite rounding
  if(dot(cross(b-a,p-a),n)<e||dot(cross(c-b,p-b),n)<e||dot(cross(a-c,p-c),n)<e) return DBL_MAX;
  double d=dot(p-a,n);return d*d/nn; }
// Exact for polyhedra + ball. Needs edges/faces lists (a triangle has 1 face, a segment 1 edge, a point none).
inline double sat(const Body&A,const Body&B,D3 shift={}) {
  Body a=A,b=B;a.ball=b.ball=0;Diff m{a,b,shift};double r=A.ball+B.ball;
  std::vector<D3> va,vb;for(D3 p:a.pts)va.push_back(a.world(p));for(D3 p:b.pts)vb.push_back(b.world(p)+shift);
  double margin=DBL_MAX; auto tryn=[&](D3 n){double l=len(n);if(l<=0)return;n=(1/l)*n;margin=std::min({margin,m.H(n),m.H(-n)});};
  double sizeA=0,sizeB=0;for(D3 p:va)sizeA=std::max(sizeA,len(p-va[0]));for(D3 p:vb)sizeB=std::max(sizeB,len(p-vb[0]));
  for(auto&f:A.faces) tryn(cross(va[f[1]]-va[f[0]],va[f[2]]-va[f[0]]));
  for(auto&f:B.faces) tryn(cross(vb[f[1]]-vb[f[0]],vb[f[2]]-vb[f[0]]));
  for(auto&e:A.edges)for(auto&g:B.edges){D3 d1=va[e[1]]-va[e[0]],d2=vb[g[1]]-vb[g[0]],n=cross(d1,d2);if(len(n)>1e-12*len(d1)*len(d2))tryn(n);}
  // A flat body in the plane of an edge of the other gives a flat A-B, whose sides are perpendicular to the face normal and an edge.
  // Every extra direction is a valid upper bound, so trying more than needed is harmless.
  auto flat=[&](const Body&F,const std::vector<D3>&vf){ if(F.faces.size()!=1)return; auto&f=F.faces[0];D3 n=cross(vf[f[1]]-vf[f[0]],vf[f[2]]-vf[f[0]]);
    for(auto&e:A.edges)tryn(cross(n,va[e[1]]-va[e[0]]));for(auto&e:B.edges)tryn(cross(n,vb[e[1]]-vb[e[0]])); };
  flat(A,va);flat(B,vb);
  if(A.faces.empty()&&B.faces.empty()) { if(A.edges.empty()||B.edges.empty()) margin=-1; else if(margin==DBL_MAX) margin=-1; }
  if(margin>=0&&margin<DBL_MAX) return r+margin;
  double best=DBL_MAX;
  for(D3 p:va)for(D3 q:vb)best=std::min(best,dot(p-q,p-q));
  for(auto&e:A.edges)for(auto&g:B.edges)best=std::min(best,segseg(va[e[0]],va[e[1]],vb[g[0]],vb[g[1]]));
  for(auto&e:A.edges)for(D3 q:vb)best=std::min(best,segseg(va[e[0]],va[e[1]],q,q));
  for(auto&g:B.edges)for(D3 p:va)best=std::min(best,segseg(p,p,vb[g[0]],vb[g[1]]));
  for(auto&f:A.faces)for(D3 q:vb)best=std::min(best,pttri(q,va[f[0]],va[f[1]],va[f[2]]));
  for(auto&f:B.faces)for(D3 p:va)best=std::min(best,pttri(p,vb[f[0]],vb[f[1]],vb[f[2]]));
  return r-std::sqrt(best);
}
// Fill edges and triangulated faces by brute force from the points (small point counts only)
inline void features(Body&b){
  auto&p=b.pts;int n=int(p.size());b.edges.clear();b.faces.clear();double s=0;for(D3 q:p)s=std::max(s,len(q-p[0]));
  if(n==1)return; if(n==2){b.edges.push_back({0,1});return;} if(n==3){b.faces.push_back({0,1,2});b.edges={{0,1},{1,2},{2,0}};return;}
  std::vector<std::vector<char>> ed(n,std::vector<char>(n,0));
  for(int i=0;i<n;++i)for(int j=i+1;j<n;++j)for(int k=j+1;k<n;++k){
    D3 m=cross(p[j]-p[i],p[k]-p[i]);double l=len(m);if(l<=1e-12*s*s)continue;m=(1/l)*m;bool pos=false,neg=false;double e=2e-7*s;
    for(int q=0;q<n;++q){double d=dot(p[q]-p[i],m);pos|=d>e;neg|=d<-e;}
    if(pos&&neg)continue;
    b.faces.push_back({i,j,k});ed[i][j]=ed[j][k]=ed[i][k]=1; // superset of true edges (diagonals of coplanar faces); harmless extra candidates
  }
  for(int i=0;i<n;++i)for(int j=i+1;j<n;++j)if(ed[i][j])b.edges.push_back({i,j});
}
}
