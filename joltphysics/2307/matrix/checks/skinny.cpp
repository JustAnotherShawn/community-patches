// Independent family: all six permutations and both query orders.
// The origin projects to (0, 0, z) with weights (9, 5, 1) / 15.
#include <Jolt/Jolt.h>
#include <Jolt/Geometry/ConvexSupport.h>
#include <Jolt/Geometry/GJKClosestPoint.h>
#include <Jolt/Geometry/AABox.h>
#include <cmath>
#include <cstdio>
#include <algorithm>
using namespace JPH;
int main() {
    long cases=0, tri=0, bad=0, badtri=0, invalid=0, axis_bad=0, dist_bad=0;
    double max_error=0, max_tri=0;
    for(float scale: {0.125f,1.0f,8.0f})
    for(int i=2;i<=22;++i)
    for(float z: {0.25f,1.0f,4.0f}) {
        const float h=std::ldexp(1.f,-i);
        const Vec3 t[]={scale*Vec3(-1,-h,z),scale*Vec3(1,2*h,z),scale*Vec3(4,-h,z)};
        const PointConvexSupport point { Vec3::sZero() };
        int order[]={0,1,2};
        do {
            const TriangleConvexSupport face(t[order[0]],t[order[1]],t[order[2]]);
            for(auto start: { Vec3::sAxisX(),-Vec3::sAxisX(),Vec3::sAxisY(),Vec3(1,1,1) })
            for(bool rev: {false,true}) {
                ++cases;
                Vec3 a=Vec3::sZero(),b=Vec3::sZero(),axis=rev?-start:start;
                GJKClosestPoint gjk;
                const float d=rev? gjk.GetClosestPoints(point,face,1.0e-4f*scale,FLT_MAX,axis,b,a)
                                 : gjk.GetClosestPoints(face,point,1.0e-4f*scale,FLT_MAX,axis,a,b);
                Vec3 y[4],p[4],q[4]; uint n=0;gjk.GetClosestPointsSimplex(y,p,q,n);
                const double err=double((a/scale-Vec3(0,0,z)).Length());
                const double ax=double(((rev?-axis:axis)/scale+Vec3(0,0,z)).Length());
                const double dd=std::abs(std::sqrt(double(d))/scale-z);
                const bool fail=err>.01;
                if (!std::isfinite(err+ax+dd) || !b.IsNearZero())++invalid;
                if (ax>.01) ++axis_bad;
                if (dd>.01) ++dist_bad;
                if (fail && bad<3) std::printf("first: %g %d %g %d%d%d %d %u err=%g ax=%g\n",scale,i,z,order[0],order[1],order[2],rev,n,err,ax);
                if (fail)++bad;
                max_error=std::max(max_error,err);
                if(n==3) {++tri;if(fail)++badtri;max_tri=std::max(max_tri,err);}
            }
        } while(std::next_permutation(order,order+3));
    }
    std::printf("calls=%ld tri=%ld invalid=%ld dist=%ld axis=%ld witness=%ld tri_witness=%ld max=%g tri_max=%g\n",cases,tri,invalid,dist_bad,axis_bad,bad,badtri,max_error,max_tri);
}
