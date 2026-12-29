// Exact signed depth of two Jolt convex shapes: the certified search of ref.h on the support functions of the shapes themselves
// (core points from Jolt, transformed in double, convex radius added in double). No GJK or EPA is involved.
#pragma once
#include "ref.h"
#include <Jolt/Physics/Collision/Shape/ConvexShape.h>
struct JFrame { ref::D3 X, Y, Z, P; JFrame(JPH::Mat44Arg m) { auto d = [](JPH::Vec3 v) { return ref::D3{double(v.GetX()), double(v.GetY()), double(v.GetZ())}; }; JPH::Quat q = m.GetQuaternion(); double x = q.GetX(), y = q.GetY(), z = q.GetZ(), w = q.GetW(), n = std::sqrt(x * x + y * y + z * z + w * w); x /= n; y /= n; z /= n; w /= n;
	X = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)}; Y = {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)}; Z = {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)}; P = d(m.GetTranslation()); } };
struct JModel
{
	const JPH::ConvexShape::Support *a, *b; double ra, rb; JFrame fa, fb; JPH::ConvexShape::SupportBuffer ba, bb;
	JModel(const JPH::Shape *inA, JPH::Mat44Arg inTA, const JPH::Shape *inB, JPH::Mat44Arg inTB) : fa(inTA), fb(inTB)
	{
		a = static_cast<const JPH::ConvexShape *>(inA)->GetSupportFunction(JPH::ConvexShape::ESupportMode::ExcludeConvexRadius, ba, JPH::Vec3::sOne()); ra = double(a->GetConvexRadius());
		b = static_cast<const JPH::ConvexShape *>(inB)->GetSupportFunction(JPH::ConvexShape::ESupportMode::ExcludeConvexRadius, bb, JPH::Vec3::sOne()); rb = double(b->GetConvexRadius());
	}
	static ref::D3 one(const JPH::ConvexShape::Support *s, double r, const JFrame &f, ref::D3 n)
	{
		ref::D3 l{ref::dot(n, f.X), ref::dot(n, f.Y), ref::dot(n, f.Z)}; JPH::Vec3 p = s->GetSupport(JPH::Vec3(float(l.x), float(l.y), float(l.z)));
		ref::D3 q{double(p.GetX()), double(p.GetY()), double(p.GetZ())}; q = q + r * ref::unit(l); return f.P + q.x * f.X + q.y * f.Y + q.z * f.Z;
	}
	// support of A - B
	ref::D3 support(ref::D3 n) const { return one(a, ra, fa, n) - one(b, rb, fb, -n); }
};
// Signed depth of A against B (negative: minus the distance) and the direction from A to B
inline ref::Cert JDepth(const JPH::Shape *inA, JPH::Mat44Arg inTA, const JPH::Shape *inB, JPH::Mat44Arg inTB, double inTol = 1.0e-7) { JModel m(inA, inTA, inB, inTB); return ref::certifyT(m, inTol, 200000); }
