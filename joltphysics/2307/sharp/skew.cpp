// Compare a box crossing a long ridge with the expected intersection. One target only here.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <cmath>
#include <cstdio>
using namespace JPH;
// A long ridge from the top of a shallow pyramid to one isolated base vertex.
// The positive Z arc contributes many incident faces but none carries this ridge.
static int run() {
 Ref<Shape> box=new BoxShape(Vec3(.25f,.25f,.25f),0);
 int total=0,bad=0;
 for(int sides : {40,96}) for(float w : {.06f,.125f,.20f}) for(float h:{.031249f,.06251f,.12505f,.251f,.034f,.07935f,.0463f,.005f,.07123647f,.3f,.03457f,.15889f}) {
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
  for(float theta:{-.7f, .12f, .45789f, .77f, 1.1f}) {
  Mat44 m=Mat44::sRotationY(theta);
  DVec3 n=(b-a).Cross(DVec3(m.GetAxisX())).Normalized();
  if(n.GetY()<0)n=-n;
  double high=a.Dot(n);
  for(uint k=0;k<p->GetNumPoints();++k)if(DVec3(p->GetPoint(k)).Dot(n)>high+1.e-10){high=1.e100;break;}
  if(high>1.e99)continue;
  double best=-2;int ahead=0;
  for(uint i=0;i<p->GetNumFacesForPoint(tip);++i){
   uint f=p->GetFaceForPoint(tip,i);uint ids[256];uint count=p->GetFaceVertices(f,256,ids);
   for(uint j=0;j<count;++j)if(ids[j]==tail)best=std::max(best,n.Dot(DVec3(p->GetPlanes()[f].GetNormal()).Normalized()));
  }
  for(uint i=0;i<p->GetNumFacesForPoint(tip);++i)
   if(n.Dot(DVec3(p->GetPlanes()[p->GetFaceForPoint(tip,i)].GetNormal()).Normalized())>best+1.e-7)++ahead;
  for(float t:{.1f,.25f,.5f,.75f,.9f})for(float um:{.75f,1.5f,4.f,10.f,30.f,60.f}){
    DVec3 edge=a+(b-a)*double(t);
    const DVec3 shift=(DVec3(m.GetAxisZ())-DVec3(m.GetAxisY()))*.25;
    Vec3 center=Vec3(edge-shift-n*(double(um)*1.e-6)); m.SetTranslation(center);
    DVec3 corner=DVec3(center)+shift;
    double depth=high-n.Dot(corner);
    DVec3 witness=corner+depth*n;
    if((witness-edge).Length()>1.e-6 || depth<=0)return 4;
    ShapeCast cast(box,Vec3::sOne(),m,Vec3(1,0,0)-.002f*Vec3(n));
    ShapeCastSettings st;st.mReturnDeepestPoint=true;st.mBackFaceModeConvex=EBackFaceMode::CollideWithBackFaces;
    ClosestHitCollisionCollector<CastShapeCollector> col;
    CollisionDispatch::sCastShapeVsShapeLocalSpace(cast,st,hull,Vec3::sOne(),ShapeFilter(),Mat44::sIdentity(),SubShapeIDCreator(),SubShapeIDCreator(),col);
    double observed=-1,err=-1,angle=-1;
    if(col.HadHit()&&col.mHit.mFraction==0){
     observed=col.mHit.mPenetrationDepth*1.e6;
     err=(DVec3(col.mHit.mContactPointOn2)-witness).Length()*1.e6;
     angle=(DVec3(col.mHit.mPenetrationAxis.Normalized())+n).Length();
    }
    bool flag=observed<0 || std::abs(observed-depth*1.e6)>5. || err>5. || angle>1.e-4;
    printf("%.7f ",theta); printf("%d %.4f %.5f %.3f %.2f %u %d %.6f %.6f %.6f %.8f %d\n",sides,w,h,t,um,p->GetNumFacesForPoint(tip),ahead,depth*1.e6,observed,err,angle,int(flag));
    ++total; bad+=int(flag);
   }
  }
 }
 fprintf(stderr,"flags %d/%d\n",bad,total);return 0;
}
int main(){RegisterDefaultAllocator(); Factory::sInstance=new Factory;RegisterTypes();int rc=run();UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;return rc;}
