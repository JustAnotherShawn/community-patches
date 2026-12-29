// Axis-aligned point/box controls. Every extent, position and gap is dyadic.
// See README.md for the distinction between distance errors and witness flags.
#include <Jolt/Jolt.h>
#include <Jolt/Geometry/GJKClosestPoint.h>
#include <Jolt/Geometry/ConvexSupport.h>
#include <Jolt/Geometry/AABox.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace JPH;

struct Counts
{
    int n = 0, zeros = 0, nonfinite = 0, over_mm = 0, over_cm = 0, bad_normal = 0;
    int witness = 0, cap_high = 0, cap_zero = 0, cap_infinite = 0;
    float worst = 0, worst_witness = 0, worst_cap = 0;

    void Print(float extent) const
    {
        std::printf("%g %d %d %d %d %d %.9g %d %d %.9g %d %d %d %.9g\n",
            extent, n, zeros, nonfinite, over_mm, over_cm, worst, bad_normal,
            witness, worst_witness, cap_high, cap_zero, cap_infinite, worst_cap);
    }
};

static void Test(Counts &c, Vec3 h, Vec3 center, float sign, float gap, bool reverse)
{
    const AABox box(-h, h);
    const PointConvexSupport pt { center };
    const float tolerance = 1.e-4f;
    Vec3 v, a, b;
    auto run = [&](float cap)
    {
        GJKClosestPoint gjk;
        v = Vec3::sAxisX();
        return reverse? gjk.GetClosestPoints(box, pt, tolerance, cap, v, b, a)
                      : gjk.GetClosestPoints(pt, box, tolerance, cap, v, a, b);
    };

    ++c.n;
    const float d = run(FLT_MAX);
#ifdef GRID_COMPARE
    // One error in metres per pose, in loop order. A negative sentinel
    // distinguishes a false zero or invalid result from a measured point.
    const float observed = d == 0 ? -1.0f : !(d > 0 && d < FLT_MAX) ? -2.0f
        : (b - (center - Vec3(0, 0, sign * gap))).Length();
    if (std::fwrite(&observed, sizeof(observed), 1, stderr) != 1)
        std::abort();
#endif
    if (d == 0)
        ++c.zeros;
    else if (!(d > 0 && d < FLT_MAX))
        ++c.nonfinite;
    else
    {
        const float err = std::abs(std::sqrt(d) - gap);
        c.over_mm += err > 0.001f;
        c.over_cm += err > 0.01f;
        c.worst = std::max(c.worst, err);
        c.bad_normal += v.NormalizedOr(Vec3::sZero()).GetZ() * sign * (reverse? 1 : -1) < .9998f;
        const float witness = (b - (center - Vec3(0, 0, sign * gap))).Length();
        c.witness += witness > std::max(tolerance, 2.e-6f * h.GetX());
        c.worst_witness = std::max(c.worst_witness, witness);
    }

    const float cap = gap * gap;
    const float limited = run(cap);
    if (limited == 0)
        ++c.cap_zero;
    else if (!(limited > 0 && limited < FLT_MAX))
        ++c.cap_infinite;
    else if (limited > cap)
    {
        ++c.cap_high;
        c.worst_cap = std::max(c.worst_cap, std::sqrt(limited) - gap);
    }
}

int main()
{
    RegisterDefaultAllocator();
    std::puts("extent n zero invalid over_mm over_cm worst normal witness max_witness cap_high cap_zero cap_invalid max_cap_error");
    for (float extent : {1.f, 10.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 4000.f})
    {
        Counts c;
        for (float y : {.25f, .5f, 1.f})
        for (float z : {.0625f, .125f, .25f, .5f, 1.f})
        for (int i = -8; i <= 8; ++i)
        for (int k = 0; k <= 10; ++k)
        for (int j = 0; j <= 10; ++j)
        for (float side : {1.f, -1.f})
        for (bool reverse : {false, true})
        for (float shift : {0.f, .125f})
        for (float sign : {-1.f, 1.f})
        {
            const float gap = std::ldexp(1.f + j/16.f, k - 8);
            const Vec3 center(side * (extent - shift), y * (float(i) / 8.f), sign * (z + gap));
            Test(c, Vec3(extent, y, z), center, sign, gap, reverse);
        }
        c.Print(extent);
    }
}
