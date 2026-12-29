// Shared generator + checker: builds the same geometry for Jolt and for ref.h, runs one CollideShape query, measures errors.
#pragma once
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/TriangleShape.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include "ref.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
using namespace JPH;
struct Rng { uint64_t s; uint32_t next(){uint64_t x=(s+=0x9e3779b97f4a7c15ULL);x=(x^(x>>30))*0xbf58476d1ce4e5b9ULL;x=(x^(x>>27))*0x94d049bb133111ebULL;return uint32_t((x^(x>>31))>>32);}
  float u(){return float(next()>>8)*0x1p-24f;} float pm(){return 2*u()-1;} int n(int k){return int(next()%uint32_t(k));} float lo(float a,float b){return a+u()*(b-a);} float lg(float a,float b){return a*std::exp2(u()*std::log2(b/a));} };
enum Type { BOX,SPHERE,CAPSULE,CYLINDER,TETRA,HULL,PLATE,NEEDLE,TRI,NTYPES };
static const char*kTypeName[]={"box","sphere","capsule","cylinder","tetra","hull","plate","needle","triangle"};
struct Item { RefConst<Shape> shape; ref::Body sharp, round; Type type; float size=0; bool hasRound=false; std::string text; };
inline ref::D3 d3(Vec3 v){return {double(v.GetX()),double(v.GetY()),double(v.GetZ())};}
inline void boxBody(ref::Body&b,ref::D3 h,double r){ b=ref::Body();b.ball=r;for(int i=0;i<8;++i)b.pts.push_back({i&1?h.x:-h.x,i&2?h.y:-h.y,i&4?h.z:-h.z});
  b.faces={{0,1,2},{0,1,4},{0,2,4}};b.edges={{0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7}}; }
// sat() tries both signs of each normal, so three box faces suffice for the margin, but the distance part needs all six
inline void boxFaces(ref::Body&b){ b.faces={{0,1,3},{0,3,2},{4,5,7},{4,7,6},{0,1,5},{0,5,4},{2,3,7},{2,7,6},{0,2,6},{0,6,4},{1,3,7},{1,7,5}}; }
struct Gen { Rng&g; bool snap; float s; // snap: dyadic sizes
  float dim(float a,float b){ if(snap) return s*float(1+g.n(int(b*16)))/16.0f; return s*g.lo(a,b);} };
inline bool makeItem(Item&it,Type t,Rng&g,bool snap,float s,float cr) { // cr: convex radius, 0 = sharp
  Gen q{g,snap,s}; it.type=t; char buf[1024]; it.hasRound=false;
  switch(t){
  case BOX: { Vec3 h(q.dim(.1f,1.5f),q.dim(.1f,1.5f),q.dim(.1f,1.5f)); float r=min(cr,0.5f*h.ReduceMin()); BoxShape*b=new BoxShape(h,r); it.shape=b; boxBody(it.sharp,d3(h),0);boxFaces(it.sharp);
    if(r>0){ref::D3 i=d3(h);boxBody(it.round,{i.x-r,i.y-r,i.z-r},r);boxFaces(it.round);it.hasRound=true;} it.size=2*h.ReduceMin(); snprintf(buf,1024,"Box(%.9g,%.9g,%.9g; r=%.9g)",h.GetX(),h.GetY(),h.GetZ(),r);break;}
  case SPHERE: {float r=q.dim(.1f,1.f);it.shape=new SphereShape(r);it.sharp=ref::Body();it.sharp.pts={{0,0,0}};it.sharp.ball=r;it.size=2*r;snprintf(buf,1024,"Sphere(%.9g)",r);break;}
  case CAPSULE: {float h=q.dim(.05f,1.5f),r=q.dim(.05f,1.f);it.shape=new CapsuleShape(h,r);it.sharp=ref::Body();it.sharp.pts={{0,-h,0},{0,h,0}};it.sharp.edges={{0,1}};it.sharp.ball=r;it.size=2*r;snprintf(buf,1024,"Capsule(%.9g,%.9g)",h,r);break;}
  case CYLINDER: {float h=q.dim(.05f,1.5f),R=q.dim(.05f,1.f);float r=min(cr,0.5f*min(h,R));it.shape=new CylinderShape(h,R,r);it.sharp=ref::Body();it.sharp.discs={{-h,R},{h,R}};it.size=2*min(h,R);
    if(r>0){it.round=ref::Body();it.round.discs={{-double(h)+r,double(R)-r},{double(h)-r,double(R)-r}};it.round.ball=r;it.hasRound=true;} snprintf(buf,1024,"Cylinder(%.9g,%.9g; r=%.9g)",h,R,r);break;}
  case TRI: { Vec3 p[3]; for(;;){ for(auto&v:p)v=snap? s*Vec3(float(g.n(33)-16),float(g.n(33)-16),float(g.n(33)-16))/16.0f : s*Vec3(g.pm(),g.pm(),g.pm()); if(!snap&&g.n(3)==0){p[2]=p[0]+g.u()*(p[1]-p[0])+s*std::exp2(-float(1+g.n(12)))*Vec3(g.pm(),g.pm(),g.pm());} if((p[1]-p[0]).Cross(p[2]-p[0]).Length()>1e-4f*s*s)break; }
    it.shape=new TriangleShape(p[0],p[1],p[2],0.0f);it.sharp=ref::Body();for(auto&v:p)it.sharp.pts.push_back(d3(v));ref::features(it.sharp);it.size=(p[1]-p[0]).Cross(p[2]-p[0]).Length()/max((p[1]-p[0]).Length(),max((p[2]-p[0]).Length(),(p[2]-p[1]).Length()));
    it.size=max(it.size,0.02f*s);
    snprintf(buf,1024,"Triangle((%.9g,%.9g,%.9g),(%.9g,%.9g,%.9g),(%.9g,%.9g,%.9g))",p[0].GetX(),p[0].GetY(),p[0].GetZ(),p[1].GetX(),p[1].GetY(),p[1].GetZ(),p[2].GetX(),p[2].GetY(),p[2].GetZ());break;}
  default: { Array<Vec3> p; int n=t==TETRA?4:(t==HULL?5+g.n(8):6+g.n(4)); Vec3 sc=t==PLATE?Vec3(1,0.02f,1):t==NEEDLE?Vec3(0.03f,1,0.03f):Vec3::sOne();
    for(int i=0;i<n;++i){Vec3 v=snap?Vec3(float(g.n(17)-8),float(g.n(17)-8),float(g.n(17)-8))/8.0f:Vec3(g.pm(),g.pm(),g.pm());p.push_back(s*sc*v);}
    ConvexHullShapeSettings cs(p,0.0f);auto r=cs.Create();if(r.HasError())return false;const ConvexHullShape*h=static_cast<const ConvexHullShape*>(r.Get().GetPtr());it.shape=h;it.sharp=ref::Body();
    int w=snprintf(buf,1024,"Hull[");for(uint i=0;i<h->GetNumPoints();++i){Vec3 v=h->GetPoint(i);it.sharp.pts.push_back(d3(v));if(w<900)w+=snprintf(buf+w,1024-w,"(%.9g,%.9g,%.9g)",v.GetX(),v.GetY(),v.GetZ());}snprintf(buf+w,1024-w,"]");
    ref::features(it.sharp);it.size=2*h->GetInnerRadius();if(!(it.size>0.002f*s))return false; if(t!=PLATE&&t!=NEEDLE&&it.size<0.05f*s)return false;break;}
  }
  it.text=buf; if(!it.hasRound) it.round=it.sharp; return true; }
inline void place(Item&i,Mat44Arg m){for(ref::Body*b:{&i.sharp,&i.round}){b->X=d3(m.GetAxisX());b->Y=d3(m.GetAxisY());b->Z=d3(m.GetAxisZ());b->P=d3(m.GetTranslation());}}
struct Lim { double lo,hi; ref::D3 n; };
// signed depth of A against B+shift
inline Lim depthOf(const ref::Body&a,const ref::Body&b,double tol,ref::D3 shift={}){ if(a.poly()&&b.poly()){double d=ref::sat(a,b,shift);return {d,d,{}};} auto c=ref::certify({a,b,shift},tol,40000);return {c.lo,c.hi,c.n}; }
inline double outside(const ref::Body&b,ref::D3 p){ // distance of p outside of b (0 if inside)
  if(b.poly()){ref::Body q;q.pts={p};return std::max(0.0,-ref::sat(b,q));}
  ref::D3 d=p-b.P;double y=ref::dot(d,b.Y),h=std::hypot(ref::dot(d,b.X),ref::dot(d,b.Z));double H=b.discs[1].y,R=b.discs[1].r;return std::max(0.0,std::hypot(std::max(0.0,std::abs(y)-H),std::max(0.0,h-R))-b.ball); }
struct Res { bool hit=false; double depth=0; double e[6]={0,0,0,0,0,0}; Vec3 axis=Vec3::sZero(),p1=Vec3::sZero(),p2=Vec3::sZero(); };
enum { MISS,FALSEHIT,LOW,HIGH,RESID,WITNESS };
static const char*kErr[]={"miss","falsehit","shallow","deep","overlap-left","points"};
// Run 1 on 2, or reversed, and express the result as A(=1) against B(=2)
inline Res query(const Item&A,Mat44Arg ta,const Item&B,Mat44Arg tb,bool rev,float sep,const Lim&sharp,const Lim&round,double tol) {
  Res r; CollideShapeSettings s; s.mMaxSeparationDistance=sep; s.mBackFaceMode=EBackFaceMode::CollideWithBackFaces; s.mActiveEdgeMode=EActiveEdgeMode::CollideWithAll;
  ClosestHitCollisionCollector<CollideShapeCollector> c;
  CollisionDispatch::sCollideShapeVsShape(rev?B.shape:A.shape,rev?A.shape:B.shape,Vec3::sOne(),Vec3::sOne(),rev?tb:ta,rev?ta:tb,SubShapeIDCreator(),SubShapeIDCreator(),s,c);
  r.hit=c.HadHit(); double lim=-double(sep);
  if(!r.hit){ r.e[MISS]=std::max(0.0,round.lo-lim); return r; }
  CollideShapeResult h=rev?c.mHit.Reversed():c.mHit; r.depth=h.mPenetrationDepth;r.axis=h.mPenetrationAxis;r.p1=h.mContactPointOn1;r.p2=h.mContactPointOn2;
  ref::D3 n=ref::unit(d3(r.axis)); if(!std::isfinite(r.depth+ref::dot(n,n)+ref::dot(d3(r.p1),d3(r.p2)))||ref::len(n)<.5){for(double&x:r.e)x=1e9;return r;}
  r.e[FALSEHIT]=std::max(0.0,lim-sharp.hi);
  r.e[LOW]=std::max(0.0,round.lo-r.depth); r.e[HIGH]=std::max(0.0,r.depth-sharp.hi);
  ref::Diff m{A.round,B.round}; double hn=m.H(n)-r.depth;
  if(hn>tol) { ref::D3 sh=r.depth*n; Lim l=depthOf(A.round,B.round,tol,sh); r.e[RESID]=std::max(0.0,l.lo); }
  ref::D3 p1=d3(r.p1),p2=d3(r.p2); // contact points must lie on the shapes and differ by depth * axis
  double w=ref::len((p1-p2)-r.depth*n); w=std::max({w,outside(A.sharp,p1),outside(B.sharp,p2)}); r.e[WITNESS]=w; return r; }
