// Pythagorean triples put the point of closest approach exactly at t = 1/2.
// All vector components and radii are exact binary32 values on this grid.
#include <Jolt/Jolt.h>
#include <Jolt/Geometry/RaySphere.h>
#include <Jolt/Geometry/RayCylinder.h>
#include <cmath>
#include <cstdio>
using namespace JPH;

int main()
{
    struct Triple { int a, b, c; };
    const Triple triples[] = { {3,4,5}, {5,12,13}, {8,15,17}, {7,24,25},
                               {20,21,29}, {12,35,37}, {9,40,41} };
    constexpr float unit = 0x1p-14f;
    int failures = 0;
    for (int delta : {-1, 0, 1})
    {
        int count = 0, sphere = 0, cylinder = 0, roots = 0, travel = 0;
        for (auto [a, b, c] : triples)
        for (int scale = 1; scale <= 128; ++scale)
        for (int back : {32, 153, 4095, 8192, 53117, 98000})
        for (int sign : {-1, 1})
        {
            // The tangent point (a, b)*scale and direction (b, -a)
            // are orthogonal. Reflect in X to exercise both signs.
            Vec3 origin(sign*(a*scale - b*back)*unit, 0, (b*scale + a*back)*unit);
            Vec3 direction(sign*2*b*back*unit, 0, -2*a*back*unit);
            const int r = c*scale + delta;
            const bool hit = delta >= 0;
            const int expected_roots = delta + 1;
            const double length = 2.0*c*back*unit;
            const double t = !hit ? 0.0 : 0.5 - std::sqrt(double(r*r - c*c*scale*scale))*unit/length;
            const float fs = RaySphere(origin, direction, Vec3::sZero(), r*unit);
            const float fc = RayCylinder(origin, direction, r*unit);
            float lo = 0, hi = 0;
            const int n = RaySphere(origin, direction, Vec3::sZero(), r*unit, lo, hi);
            ++count;
            sphere += (fs != FLT_MAX) != hit;
            cylinder += (fc != FLT_MAX) != hit;
            roots += n != expected_roots;
            auto off = [&](double f, double target) {
                return !std::isfinite(f) || std::abs(f - target)*length > 0.001;
            };
            if (hit && fs != FLT_MAX && fc != FLT_MAX && n == expected_roots)
                travel += off(fs, t) || off(fc, t) || off(lo, t) || off(hi, 1.0 - t);
        }
        std::printf("radius_delta=%d rays=%d sphere_mismatch=%d cylinder_mismatch=%d root_count_mismatch=%d travel_over_mm=%d\n",
                    delta, count, sphere, cylinder, roots, travel);
        failures += sphere + cylinder + roots + travel;
    }
    return failures != 0;
}
