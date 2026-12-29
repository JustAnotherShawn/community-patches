// Independent finite edge / edge contacts near the cap of a sharp prism.
// No random numbers or precomputed answers. Each edge of the stored cap is tested.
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
#include <cstdlib>
#include <vector>
#include <algorithm>
using namespace JPH;
struct P {double x,y,z;};
static P operator+(P a,P b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
static P operator-(P a,P b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
static P operator*(P a,double s){return {s*a.x,s*a.y,s*a.z};}
static P cross(P a,P b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
static double dot(P a,P b){return a.x*b.x+a.y*b.y+a.z*b.z;}
static double norm(P a){return std::sqrt(dot(a,a));}
static P unit(P a){return a*(1./norm(a));}
static P read(Vec3 p){return {p.GetX(),p.GetY(),p.GetZ()};}
static Vec3 narrow(P p){return Vec3(float(p.x),float(p.y),float(p.z));}
static void require(bool good){if (!good) {std::fprintf(stderr,"invalid reference geometry\n"); std::exit(2);}}
static void test(int count)
{
    Array<Vec3> input;
    for(int i=0;i<count;++i)
        for(float y:{-.3f,.3f})
            input.push_back(Vec3(.5f*Cos(2*JPH_PI*float(i)/float(count)),y,.5f*Sin(2*JPH_PI*float(i)/float(count))));
    Ref<Shape> target = ConvexHullShapeSettings(input,0.f).Create().Get();
    const auto &hull=*static_cast<const ConvexHullShape *>(target.GetPtr());
    require(hull.GetNumPoints()==uint(2*count));
    std::vector<P> vertices,cap;
    for(uint i=0;i<hull.GetNumPoints();++i) vertices.push_back(read(hull.GetPoint(i)));
    for(uint f=0;f<hull.GetNumFaces();++f)
    {
        uint ids[256];
        if(hull.GetFaceVertices(f,256,ids)==uint(count) && vertices[ids[0]].y>0)
            for(int j=0;j<count;++j) cap.push_back(vertices[ids[j]]);
    }
    require(int(cap.size())==count);
    for(P v:cap)
    {
        require(v.y==cap[0].y);
        bool bottom=false;
        for(P other:vertices)
            if(v.x==other.x && v.z==other.z && other.y<0) bottom=true;
        require(bottom);
    }
    Shape::SupportingFace sampled;
    hull.GetSupportingFace(SubShapeID(),-Vec3::sAxisY(),Vec3::sOne(), Mat44::sIdentity(),sampled);
    Vec3 half(.5f,.4f,.3f);
    Ref<Shape> box=new BoxShape(half,0.f);
    constexpr P up{0,1,0};
    int trial=0;
    for(int k=0;k<count;++k)
    for(double tilt:{.0004,.004,.04,.4,1.0})
    for(double skew:{0.,.62,1.35})
    for(double micron:{.9,5.,75.})
    {
        ++trial;
        P q=cap[k], v=cap[(k+1)%count]-q, w=unit(v);
        P outward=unit(cross(w,up));
        if(dot(outward,q)<0) outward=outward*(-1);
        P intended=up*(-std::cos(tilt))-outward*std::sin(tilt);
        P edge=unit(cross(w,intended))*std::cos(skew)+w*std::sin(skew);
        P perp=unit(cross(edge,intended));
        P y0=unit(intended-perp), z0=unit(intended+perp);
        Mat44 m=Mat44::sIdentity();
        m.SetAxisX(narrow(edge)); m.SetAxisY(narrow(y0)); m.SetAxisZ(narrow(z0));
        P x=read(m.GetAxisX()), y=read(m.GetAxisY()), z=read(m.GetAxisZ());
        P n=unit(cross(x,v)); if(dot(n,intended)<0) n=n*(-1);
        P shoulder=y*half.GetY()+z*half.GetZ();
        m.SetTranslation(narrow(q+v*.41+n*(micron*1.e-6)-shoulder-x*.13));
        P center=read(m.GetTranslation()), p=center+shoulder, r=q-p;
        // Recover the exact finite contact location after matrix and translation rounding.
        double det=dot(cross(x,v),n);
        double a=dot(cross(r,v),n)/det, b=dot(cross(r,x),n)/det;
        P pA=p+x*a, pB=q+v*b;
        double h=dot(pA-pB,n);
        require(h>0 && std::abs(a)<.5 && b>0 && b<1 && norm(pA-pB-n*h)<1.e-12);
        // Recheck the minimum over every face normal and every real edge pair.
        double runner=1.e30;
        auto overlap=[&](P d)
        {
            double low=1.e30;
            for(P point:vertices) low=std::min(low,dot(point,d));
            return dot(d,center)+std::abs(dot(x,d))*half.GetX()+std::abs(dot(y,d))*half.GetY()+std::abs(dot(z,d))*half.GetZ()-low;
        };
        require(std::abs(overlap(n)-h)<1.e-12);
        auto axis=[&](P d)
        {
            if(norm(d)<1.e-12) return;
            d=unit(d);
            double first=overlap(d),second=overlap(d*(-1));
            require(first>=h-1.e-11 && second>=h-1.e-11);
            if(norm(d-n)>1.e-4) runner=std::min(runner,first);
            if(norm(d+n)>1.e-4) runner=std::min(runner,second);
        };
        axis(cross(x,y)); axis(cross(y,z)); axis(cross(z,x)); axis(up);
        for(P u:{x,y,z}) axis(cross(u,up));
        for(int i=0;i<count;++i)
        {
            P e=cap[(i+1)%count]-cap[i];
            axis(cross(e,up));
            for(P u:{x,y,z}) axis(cross(u,e));
        }
        bool miss=false,extra=false,direction=false;
        double err=1.e20,pt=1.e20,sideA=1.e20,sideB=1.e20,depthDiff=1.e20;
        P tangent=unit(cross(w,n));
        for(int j=0;j<3;++j)
        {
            Vec3 motion=narrow(tangent+n*(j==1?-.0002:.0002));
            ShapeCast cast(box,Vec3::sOne(),m,motion);
            ShapeCastSettings st;
            if(j==2){st.mBackFaceModeConvex=EBackFaceMode::CollideWithBackFaces;st.mReturnDeepestPoint=true;}
            ClosestHitCollisionCollector<CastShapeCollector> col;
            CollisionDispatch::sCastShapeVsShapeWorldSpace(cast,st,target,Vec3::sOne(),ShapeFilter(),Mat44::sIdentity(),SubShapeIDCreator(),SubShapeIDCreator(),col);
            bool initial=col.HadHit() && col.mHit.mFraction==0;
            if(j==0) miss=!initial;
            if(j==1) extra=col.HadHit();
            if(j==2 && initial)
            {
                err=norm(read(col.mHit.mPenetrationAxis.NormalizedOr(Vec3::sZero()))-n);
                P A=read(col.mHit.mContactPointOn1), B=read(col.mHit.mContactPointOn2);
                pt=std::max(norm(A-pA),norm(B-pB));
                sideA=-1.e20;
                for(P d:{unit(cross(x,y)),unit(cross(y,z)),unit(cross(z,x))})
                {
                    double limit=std::abs(dot(x,d))*half.GetX()+std::abs(dot(y,d))*half.GetY()+std::abs(dot(z,d))*half.GetZ();
                    sideA=std::max(sideA,std::abs(dot(A-center,d))-limit);
                }
                double bottom=1.e20;
                for(P other:vertices) bottom=std::min(bottom,other.y);
                sideB=std::max(B.y-cap[0].y,bottom-B.y);
                for(int i=0;i<count;++i)
                {
                    P outwardFace=unit(cross(cap[(i+1)%count]-cap[i],up));
                    if(dot(outwardFace,cap[i])<0) outwardFace=outwardFace*(-1);
                    sideB=std::max(sideB,dot(outwardFace,B-cap[i]));
                }
                depthDiff=std::abs(norm(A-B)-h);
                if(std::getenv("FOCUS") && count==15 && trial==361)
                {
                    auto show=[](const char *label,P vec) { std::fprintf(stderr,"%s %.12g %.12g %.12g\n",label,vec.x,vec.y,vec.z); };
                    show("X",x); show("Y",y); show("Z",z); show("T",center); show("cast",read(motion)); show("n",n);
                    show("capStart",q); show("capEnd",q+v); show("expectA",pA); show("expectB",pB);
                    show("actualA",A); show("actualB",B);
                }
            }
        }
        direction=!(err<=1.e-4);
        std::printf("%d\t%u\t%d\t%d\t%.6g\t%.6g\t%.6g\t%.8g\t%.8g\t%d\t%d\t%d\t%.8g\t%.8g\t%.8g\t%.8g\t%.8g\n",count,unsigned(sampled.size()),trial,k,tilt,skew,micron,1.e6*h,1.e6*(runner-h),int(miss),int(extra),int(direction),err,1.e6*pt,1.e6*sideA,1.e6*sideB,1.e6*depthDiff);
    }
}
int main()
{
    RegisterDefaultAllocator();Factory::sInstance=new Factory;RegisterTypes();
    std::puts("sides\treturned\tcase\tedge\ttilt_rad\tskew_rad\trequested_um\tdepth_um\tmargin_um\tmiss\textra\twrong\tdirection_error\tpoint_error_um\toutside_a_um\toutside_b_um\tdepth_error_um");
    for(int n:{8,12,15,16,17,23,30,31,32,33,39,40,41,47,48,49,63,64}) test(n);
    UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;
}
