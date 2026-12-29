// Independent local-space reference for a rigidly rotated box. Positive Y gap is
// known because X and Z are in range. Never put a cutoff within 0.2 mm of it.
#include <Jolt/Jolt.h>
#include <Jolt/Geometry/AABox.h>
#include <Jolt/Geometry/GJKClosestPoint.h>
#include <cstdio>
#include <cmath>
#include <algorithm>
using namespace JPH;
struct SamplePoint { Vec3 p; Vec3 GetSupport(Vec3Arg) const { return p; } };
int main()
{
    RegisterDefaultAllocator();
    uint32 state = 94257;
    auto unit = [&]() { state = state * 1664525U + 1013904223U; return float(state >> 8) / 16777216.0f; };
    for (int order : { 0, 1 })
    {
        state = 94257;
        int inside = 0, inside_err = 0, outside = 0, false_zero = 0, invalid = 0, inaccurate = 0, loose_err = 0, tight_err = 0;
        double worst = 0.0;
        for (int i = 0; i < 150000; ++i)
        {
            const float hx=unit(), hy=unit(), hz=unit();
            const Vec3 h(5 + 95*hx, 0.03f + 0.9f*hy, 0.01f + 0.7f*hz);
            const AABox box(-h, h);
            const float xangle=unit(), yangle=unit(), zangle=unit();
            const Mat44 rot = Mat44::sRotationX(xangle*6) * Mat44::sRotationY(yangle*6) * Mat44::sRotationZ(zangle*6);
            const TransformedConvexObject target(rot, box);
            const float offset = (i % 5 == 0? -1.f : 1.f) * (0.0005f + 0.02f*unit());
            const float x = i % 5 == 0? 0.8f : (i % 2 == 0? 1.0f : 0.999997f);
            const Vec3 q((i % 3? x : -x) * h.GetX(), h.GetY() + offset, (1.8f*unit() - 0.9f)*h.GetZ());
            const SamplePoint pt { rot * q };
            const float answer = q.GetY() - h.GetY();
            auto query = [&](float limit) {
                GJKClosestPoint solver;
                Vec3 axis = Vec3::sAxisX(), a, b;
                return order? solver.GetClosestPoints(pt,target,0.0001f,limit,axis,a,b)
                            : solver.GetClosestPoints(target,pt,0.0001f,limit,axis,a,b);
            };
            const float d = query(FLT_MAX);
            if (answer <= 0) { ++inside; inside_err += d != 0; continue; }
            ++outside;
            if (d == 0) ++false_zero;
            else if (!(d > 0 && d < FLT_MAX)) ++invalid;
            else {
                double e = std::abs(std::sqrt(double(d)) - double(answer));
                worst = std::max(worst, e);
                inaccurate += e > 0.00011;
            }
            float loose = query(Square(answer + 0.0002f));
            loose_err += !(loose > 0 && loose < FLT_MAX && std::abs(std::sqrt(double(loose)) - answer) <= 0.00011);
            tight_err += query(Square(answer - 0.0002f)) != FLT_MAX;
        }
        std::printf("order=%d inside=%d invalid_inside=%d outside=%d false_zero=%d invalid=%d inaccurate=%d worst_m=%.9g loose_flags=%d tight_flags=%d\n",
            order, inside, inside_err, outside, false_zero, invalid, inaccurate, worst, loose_err, tight_err);
    }
}
