#include <Jolt/Jolt.h>
#include <Jolt/Geometry/GJKClosestPoint.h>
#include <Jolt/Geometry/ConvexSupport.h>
#include <Jolt/Geometry/AABox.h>
#include <cstdio>
#include <cmath>

using namespace JPH;

static bool Run(Vec3 h, Vec3 p)
{
    AABox box(-h, h);
    PointConvexSupport point { p };
    const float gap = -p.GetZ() - h.GetZ();
    bool ok = true;
    for (float limit : { FLT_MAX, Square(gap) })
    {
        GJKClosestPoint gjk;
        Vec3 v = Vec3::sAxisX(), a, b;
        float d = gjk.GetClosestPoints(point, box, 1.e-4f, limit, v, a, b);
        bool pass = d > 0.0f && d <= limit && d < FLT_MAX
            && std::abs(d - Square(gap)) < 1.0e-6f
            && (v - Vec3(0, 0, gap)).Length() < 1.e-4f
            && (a - p).Length() < 1.e-4f
            && (b - Vec3(p.GetX(), p.GetY(), -h.GetZ())).Length() < 1.e-4f;
        printf("%s %s expected=%.10g actual=%.10g\n", pass? "PASS" : "FAIL", limit == FLT_MAX? "unlimited" : "exact cap", gap, std::sqrt(d));
        ok &= pass;
    }
    return ok;
}

int main()
{
    RegisterDefaultAllocator();
    bool ok = Run(Vec3(1000,.469276309f,.07635125518f), Vec3(-1000,.1535134763f,-.7429507971f));
    for (Vec3 p : { Vec3(-1000,0,-1.5f), Vec3(-1000,-.15625f,-.5f), Vec3(-1000,-.125f,-.5625f) })
        ok &= Run(Vec3(1000,.25f,.0625f), p);
    return ok? 0 : 1;
}
