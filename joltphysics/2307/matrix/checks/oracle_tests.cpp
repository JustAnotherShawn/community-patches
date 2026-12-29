// clang++ -std=c++17 -O2 -ffp-contract=off oracle_tests.cpp -o oracle_tests && ./oracle_tests
#include "oracle.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>

using oracle::V;
using oracle::depth;
using oracle::distance;
using oracle::residual;
using oracle::signed_depth;

static unsigned checks = 0;
static void near(double got, double want, double tolerance = 1e-12) {
    ++checks;
    if (!(std::abs(got - want) <= tolerance)) {
        std::fprintf(stderr, "check %u got %.17g expected %.17g tolerance %.3g\n",
                     checks, got, want, tolerance);
        std::exit(1);
    }
}

static V mul(V a, double s) { return {a[0]*s, a[1]*s, a[2]*s}; }
static V sub(V a, V b) { return {a[0]-b[0], a[1]-b[1], a[2]-b[2]}; }
static V cross(V a, V b) {
    return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]};
}
static double inner(V a, V b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }

// Independent convex 1D minimization. Never partitions the parameter range.
static double by_search(V h, V a, V b) {
    const auto gap = [&](double t) {
        V p{};
        for (int i=0; i<3; ++i) {
            double x = (1-t)*a[i]+t*b[i];
            p[i] = x-std::clamp(x,-h[i],h[i]);
        }
        return std::sqrt(inner(p,p));
    };
    double l = 0, u = 1;
    for (int i=0; i<105; ++i) {
        const double p = l + (u-l) / 3, q = u - (u-l) / 3;
        if (gap(p) > gap(q)) l = p; else u = q;
    }
    return std::min({gap(0),gap(1),gap((l+u)/2)});
}

// Independent, deliberately slow: enumerate all 560 triples of the 16
// translated box corners. Every actual supporting face has one such normal.
// Any extra directions can only overestimate the minimum support.
static double by_vertices(V h, V a, V b) {
    V p[16];
    for (int i=0; i<16; ++i) {
        V corner{(i&1) ? h[0] : -h[0], (i&2) ? h[1] : -h[1], (i&4) ? h[2] : -h[2]};
        p[i] = sub(corner, (i&8) ? b : a);
    }
    double best = 1e9;
    for (int i=0; i<16; ++i) for (int j=0; j<i; ++j) for (int k=0; k<j; ++k) {
        V n = cross(sub(p[i],p[k]),sub(p[j],p[k]));
        double norm = std::sqrt(inner(n,n));
        if (!norm) continue;
        double lo = 1e9, hi = -1e9;
        for (auto &v : p) {
            double s = inner(v,n);
            lo = std::min(lo,s);
            hi = std::max(hi,s);
        }
        best = std::min(best,std::min(-lo,hi)/norm);
    }
    return best;
}

int main() {
    V box{1,1,1}, c{-.625,-.5,-.125}, origin{};
    // Sphere from Jolt #2307 and two translations, in the box frame.
    near(depth(box,c,c,1),1.375,0);
    near(residual(box,c,c,1,{0,0,-1.125}),.75,0);
    near(residual(box,c,c,1,{-1.375,0,0}),0,0);
    near(residual(box,c,c,1,{-1.625,0,0}),-.25,0);
    near(depth(box,{0,0,-10},{0,0,10},1),2);
    near(depth(box,{0,0,-10},{0,0,10},0),1);
    near(depth(box,{1,1,1},{2,2,2},.25),.25);
    near(depth(box,{2,2,2},{3,3,3},.25),0);
    near(distance(box,{2,2,2},{3,3,3}),std::sqrt(3.0));
    near(distance(box,{2,2,-3},{2,2,3}),std::sqrt(2.0));
    near(depth(box,{1.125,0,-3},{1.125,0,3},.25),.125);
    near(depth(origin,{-1,-1,-1},{1,1,1},.25),.25);
    near(depth({1,1,0},{0,0,-1},{0,0,1},.25),1.25);

    const double s2 = std::sqrt(2.0);
    const V a{.5,1.25,0}, b{1.25,.5,0}, d{.75,1.5,0}, e{1.5,.75,0};
    near(distance(box,a,b),0);
    near(depth(box,a,b,.5),.5+.25/s2);
    near(distance(box,d,e),.25/s2);
    near(depth(box,d,e,.5),.5-.25/s2);
    near(residual(box,a,b,.5,{.125+.5/s2,.125+.5/s2,0}),0);
    near(residual(box,d,e,.5,{-.125+.5/s2,-.125+.5/s2,0}),0);

    // A near-axis segment. Small nonzero cross axes must not be culled.
    for (int p=1; p<=51; ++p) {
        const double t = std::ldexp(1.0,-p);
        V x{-2,1-2*t,1+t}, y{2,1+t,1-2*t};
        near(depth(box,x,y,0),t/s2,1e-14*t);
        near(depth(box,y,x,0),t/s2,1e-14*t);
    }
    for (int p=-120; p<=120; p+=4) {
        const double k = std::ldexp(1.0,p);
        near(depth(mul(box,k),mul(a,k),mul(b,k),.5*k),k*(.5+.25/s2),1e-14*k);
        near(depth(mul(box,k),mul(d,k),mul(e,k),.5*k),k*(.5-.25/s2),1e-14*k);
    }
    std::mt19937_64 rng(2307);
    auto random = [&]() { return (rng()>>11) * 0x1p-53; };
    unsigned core = 0, exterior = 0;
    for (unsigned it=0; it<10000; ++it) {
        V h{}, u{}, v{};
        for (int i=0; i<3; ++i) {
            h[i] = random()*1.5+.01;
            u[i] = random()*6-3;
            v[i] = random()*6-3;
        }
        if (it%4==0) v[0] = u[0];
        if (it%7==0) v[1] = u[1]+std::ldexp(1.,-36);
        const double r = random()*2;
        const double gap = by_search(h,u,v);
        const double reference = (gap > 1e-13) ? r-gap : r+by_vertices(h,u,v);
        gap>1e-13 ? ++exterior : ++core;
        near(distance(h,u,v),gap);
        near(signed_depth(h,u,v,r),reference);
        near(signed_depth(h,v,u,r),reference);
        near(depth(h,u,v,r),std::max(0.,reference));
        near(residual(h,u,v,r,origin),reference);
        near(signed_depth(h,mul(u,-1),mul(v,-1),r),reference);
        // Rotate coordinate axes and check invariance.
        auto cycle=[](V z)->V{return {z[2],z[0],z[1]};};
        near(signed_depth(cycle(h),cycle(u),cycle(v),r),reference);
    }
    std::printf("Passed %u checks. Random corpus: %u core intersects, %u exterior.\n",
                checks, core, exterior);
}
