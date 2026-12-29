#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/TriangleShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Geometry/ClosestPoint.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <cstdio>
using namespace JPH;

static void probe(const Shape *mover, const Shape *base, Vec3 p, Vec3 d)
{
    const ShapeCast cast(mover, Vec3::sOne(), Mat44::sTranslation(p), d);
    for (bool both : { false, true })
    {
        ShapeCastSettings st;
        if (both)
            st.SetBackFaceMode(EBackFaceMode::CollideWithBackFaces);
        ClosestHitCollisionCollector<CastShapeCollector> col;
        CollisionDispatch::sCastShapeVsShapeWorldSpace(cast, st, base, Vec3::sOne(), ShapeFilter(), Mat44::sIdentity(), SubShapeIDCreator(), SubShapeIDCreator(), col);
        if (col.HadHit())
            std::printf("\t%.9g\t%.9g", col.mHit.mFraction, col.mHit.mPenetrationAxis.NormalizedOr(Vec3::sZero()).Dot(d.Normalized()));
        else
            std::printf("\tmiss\t-");
    }
}

static void capsule()
{
    Ref<Shape> box = new BoxShape(Vec3(0.25f, 1.5f, 1.0f), 0.0f);
    Ref<Shape> cap = new CapsuleShape(1.0f, 1.5f);
    const Mat44 b = Mat44::sTranslation(Vec3(0, 1.5f - FLT_EPSILON, 1.0f + FLT_EPSILON));
    const Mat44 c = Mat44::sRotation(Quat(0, 0, -0.70710677f, 0.70710677f));
    for (bool reverse : { false, true })
    {
        ClosestHitCollisionCollector<CollideShapeCollector> col;
        CollisionDispatch::sCollideShapeVsShape(reverse? cap : box, reverse? box : cap, Vec3::sOne(), Vec3::sOne(), reverse? c : b, reverse? b : c, SubShapeIDCreator(), SubShapeIDCreator(), CollideShapeSettings(), col);
        if (col.HadHit())
            std::printf("\t%.9g", col.mHit.mPenetrationDepth);
        else
            std::printf("\tmiss");
    }
}

// Evaluate the geometric helper independently of dispatch. This is the comparison
// that can reject an interior point on a tangent plane in the historical code.
static void plane(Vec3 a, Vec3 b, Vec3 c, Vec3 p, float r)
{
    a -= p;
    b -= p;
    c -= p;
    const Vec3 normal = (b - a).Cross(c - a).Normalized();
    uint32 feature;
    const Vec3 q = ClosestPoint::GetClosestPointOnTriangle(a, b, c, feature);
    std::printf("\t%u\t%.12g\t%.12g", feature, double(std::abs(a.Dot(normal))) - r, double(q.LengthSq()) - Square(r));
}

int main()
{
    RegisterDefaultAllocator();
    Factory::sInstance = new Factory;
    RegisterTypes();
    {
        Ref<Shape> box = new BoxShape(Vec3::sReplicate(0.5f));
        Ref<Shape> floor = new BoxShape(Vec3(10, 1, 10));
        Ref<Shape> sphere = new SphereShape(0.1f);
        Ref<Shape> tri = new TriangleShape(Vec3(-10, 0, -10), Vec3(-10, 0, 10), Vec3(10, 0, 10));
        probe(box, floor, Vec3(-5, 2, -5), Vec3(0, -2, 1));
        probe(sphere, tri, Vec3(-6, 0.1f, -5), Vec3(0, -0.1f, 0));
        plane(Vec3(-10, 0, -10), Vec3(-10, 0, 10), Vec3(10, 0, 10), Vec3(-6, 0.1f, -5), 0.1f);
        capsule();
        std::puts("");
    }
    UnregisterTypes();
    delete Factory::sInstance;
    Factory::sInstance = nullptr;
}
