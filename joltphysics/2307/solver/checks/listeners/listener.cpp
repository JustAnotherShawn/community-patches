// Contact response at a level joint with lower backing, a loaded plate, and a parallel edge hit.
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>
#include <Jolt/Physics/Collision/PhysicsMaterialSimple.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <set>
#include <string>
using namespace JPH;
struct BPL final : BroadPhaseLayerInterface {
	uint GetNumBroadPhaseLayers() const override { return 1; }
	BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer) const override { return BroadPhaseLayer(0); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
	const char *GetBroadPhaseLayerName(BroadPhaseLayer) const override { return "layer"; }
#endif
};

static void require(bool x) { if (!x) abort(); }
// The static floor is always created first. Its child material name identifies the row.
static int row(const Body &b, SubShapeID id) {
	require(b.IsStatic());
	int i = b.GetShape()->GetMaterial(id)->GetDebugName()[0] - 'A';
	require(i >= 0 && i < 3);
	return i;
}
static float mu(int i) { return i == 0 ? 0.2f : i == 1 ? 0.0f : 0.5f; }
static float combine(const Body &b, const SubShapeID &id, const Body &, const SubShapeID &) { return mu(row(b,id)); }

struct Audit final : ContactListener {
	std::string mode;
	int tick, validated, delivered, oblique, active, impulseCount, points, added, persisted, removed, expected;
	std::set<uint> past, now, gone, solved;
	Vec3 impulse;
	float effectiveMu;
	void start(int t) {
		tick = t;
		validated = delivered = oblique = active = impulseCount = points = added = persisted = removed = expected = 0;
		impulse = Vec3::sZero();
		effectiveMu = -1;
		now.clear(); gone.clear(); solved.clear();
	}
	void finish() {
		for (uint k : past) require(now.count(k) + gone.count(k) == 1);
		require(impulseCount == expected);
		past = now;
	}
	ValidateResult OnContactValidate(const Body &, const Body &b, RVec3Arg, const CollideShapeResult &m) override {
		int i = row(b,m.mSubShapeID2);
		validated |= 1 << i;
		return mode == "rejectB" && i == 1 ? ValidateResult::RejectContact : ValidateResult::AcceptContact;
	}
	void event(const Body &b, const ContactManifold &m, ContactSettings &s, bool first) {
		uint key = m.mSubShapeID1.GetValue();
		require(now.insert(key).second && past.count(key) == !first);
		first ? ++added : ++persisted;
		int i = row(b,m.mSubShapeID1);
		delivered |= 1 << i;
		points += int(m.mRelativeContactPointsOn1.size());
		if (m.mWorldSpaceNormal.GetY() < 0.9f) oblique |= 1 << i;
		if (mode == "combine") require(s.mCombinedFriction == mu(i));
		if (mode == "listener") s.mCombinedFriction = mu(i);
		if (mode == "brake") s.mCombinedFriction = 0.35f;
		if (mode == "belt") {
			s.mCombinedFriction = 0.35f;
			s.mRelativeLinearSurfaceVelocity = Vec3(-8,0,0);
		}
		if (mode == "bounce") s.mCombinedRestitution = 0.6f;
		if ((mode == "sensorB" || (mode == "lateB" && tick >= 3) || (mode == "toggleB" && (tick == 1 || tick == 4))) && i == 1) s.mIsSensor = true;
		if (mode == "massB" && i == 1) s.mInvMassScale2 = s.mInvInertiaScale2 = 0;
		if (mode == "allSensors" || (mode == "pulse" && (tick == 2 || tick == 3))) s.mIsSensor = true;
		if (mode == "bodySensor") require(s.mIsSensor);
		s.mReportContactSolved = true;
		if (!s.mIsSensor && s.mInvMassScale2 != 0) ++expected;
	}
	void OnContactAdded(const Body &b, const Body &, const ContactManifold &m, ContactSettings &s) override { event(b,m,s,true); }
	void OnContactPersisted(const Body &b, const Body &, const ContactManifold &m, ContactSettings &s) override { event(b,m,s,false); }
	void OnContactRemoved(const SubShapeIDPair &pair) override {
		uint k = pair.GetSubShapeID1().GetValue();
		require(past.count(k) && gone.insert(k).second);
		++removed;
	}
	void OnContactSolved(const Body &b, const Body &, const SolvedContactManifold &m) override {
		uint k = m.mSubShapeID1.GetValue();
		require(now.count(k) && solved.insert(k).second);
		++impulseCount;
		impulse += m.mLinearImpulse;
		if (m.mLinearImpulse.LengthSq() > 1.e-8f) {
			int i = row(b,m.mSubShapeID1);
			active |= 1 << i;
			effectiveMu = mu(i);
		}
	}
};

static int wrapper = 0;
static Vec3 scaleForWrapper() {
	switch (wrapper) {
		case 0: return Vec3::sOne();
		case 1: return Vec3(2,1,4);
		case 2: return Vec3(-2,1,4);
		case 3: return Vec3(2,-1,-4);
		case 4: return Vec3(1.7f,0.8f,0.6f);
		case 5: return Vec3(1,2,1);
		default: abort();
	}
}

static void run(const char *scene, const char *mode, bool reduce, bool reverse, bool warm, bool cache, float speed,
                BPL &bpl, TempAllocatorMalloc &ta, JobSystemSingleThreaded &js) {
	ObjectVsBroadPhaseLayerFilter of; ObjectLayerPairFilter pf;
	Audit a; a.mode = mode;
	PhysicsSystem ps; ps.Init(8, 0, 64, 64, bpl, of, pf);
	BodyInterface &bi = ps.GetBodyInterface();
	PhysicsSettings st = ps.GetPhysicsSettings();
	st.mConstraintWarmStart = warm;
	st.mUseBodyPairContactCache = cache;
	st.mUseManifoldReduction = reduce;
	ps.SetPhysicsSettings(st);
	ps.SetContactListener(&a);
	if (a.mode == "combine") ps.SetCombineFriction(combine);
	bool plate = std::string(scene) == "plate", edge = std::string(scene) == "edge";
	bool skip = std::string(scene) == "skip", grid = std::string(scene) == "grid";
	bool slow = speed < 0.06f;
	StaticCompoundShapeSettings cs;
	Ref<PhysicsMaterialSimple> mats[3];
	for (int i = 0; i < 3; ++i) {
		const char name[] = { char('A' + i), 0 };
		mats[i] = new PhysicsMaterialSimple(name, Color::sGrey);
	}
	const Vec3 scale = scaleForWrapper();
	auto box = [&](int i, Vec3 p, Vec3 h, float radius) {
		cs.AddShape(p / scale, Quat::sIdentity(), new BoxShape(h / scale.Abs(),radius / scale.Abs().ReduceMin(),mats[i]));
	};
	for (int j = 0; j < 3; ++j) {
		int i = reverse ? 2-j : j;
		if (plate) {
			if (i < 2) box(i,Vec3(i?0.25f:-0.25f,(i?0:-0.001f)-0.5f,0),Vec3(0.25f,0.5f,1),0.03f);
		} else if (edge) {
			if (i < 2) box(i,Vec3(i?0:20,0,0),Vec3(0.5f,0.5f,1),0.05f);
		} else {
			// The front row is wider than the supporting row, so 64 can't match their edges.
			float x = i == 0 ? -0.5625f : i == 1 ? -0.1875f : 0.5f;
			float y = i == 0 ? -0.501f : -0.5f;
			if (grid) for (float z : {-1.0f,1.0f}) box(i,Vec3(x,y,z),Vec3(i==2?0.5f:0.1875f,0.5f,1),0.03f);
			else box(i,Vec3(x,y,0),Vec3(i==2?0.5f:0.1875f,0.5f,i==2?2.0f:1.0f),0.03f);
		}
	}
	Ref<Shape> floor = cs.Create().Get();
	if (wrapper != 0) floor = new ScaledShape(floor,scale);
	BodyCreationSettings f(floor,RVec3::sZero(),Quat::sIdentity(),EMotionType::Static,0);
	f.mIsSensor = a.mode == "bodySensor";
	bi.CreateAndAddBody(f,EActivation::DontActivate);
	float lead = 0.03f + speed / 60.0f * 0.5f;
	RVec3 p = edge ? RVec3(-0.8f-lead,0.67f,0) : RVec3(plate?0.0f:-0.253f,0.25f,0);
	BodyCreationSettings s(new BoxShape(edge?Vec3(0.3f,0.2f,0.6f):Vec3::sReplicate(0.25f),edge?0.05f:0),p,Quat::sIdentity(),EMotionType::Dynamic,0);
	s.mFriction = s.mRestitution = s.mLinearDamping = s.mAngularDamping = 0;
	s.mAllowSleeping = false;
	if (!edge) s.mAllowedDOFs = plate ? EAllowedDOFs::TranslationY : (EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ);
	s.mLinearVelocity = Vec3(skip ? -0.15f : speed,0,0);
	if (edge) ps.SetGravity(Vec3::sZero());
	Body *b = bi.CreateBody(s);
	BodyID id = b->GetID(); bi.AddBody(id,EActivation::Activate);
	float invMass = b->GetMotionProperties()->GetInverseMass();
	for (int k = 0; k < (slow && !plate ? 20 : 12); ++k) {
		if (skip && k == 1) bi.SetLinearVelocity(id,Vec3(speed,0,0));
		a.start(k);
		Vec3 v0 = bi.GetLinearVelocity(id);
		require(ps.Update(1.0f/60,1,&ta,&js) == EPhysicsUpdateError::None);
		a.finish();
		Vec3 v = bi.GetLinearVelocity(id);
		Vec3 w = bi.GetAngularVelocity(id);
		Vec3 residual = v - v0 - ps.GetGravity() / 60.0f - a.impulse * invMass;
		require(residual.Length() < 0.0001f && !w.IsNaN());
		printf("%s\t%s\t%d\t%d\t%d\t%d\t%.3g\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\n",
			scene,mode,int(reduce),int(reverse),int(warm),int(cache),double(speed),k,a.validated,a.delivered,a.oblique,a.active,a.added,a.persisted,a.removed,a.impulseCount,a.points,
			double(bi.GetPosition(id).GetX()),double(bi.GetPosition(id).GetY()),double(v.GetX()),double(v.GetY()),double(w.GetX()),double(w.GetY()),double(residual.Length()),double(a.effectiveMu));
	}
}
int main(int argc, char **argv) {
	if (argc > 1) wrapper = std::atoi(argv[1]);
	RegisterDefaultAllocator(); Factory::sInstance = new Factory; RegisterTypes();
	TempAllocatorMalloc ta; JobSystemSingleThreaded js(cMaxPhysicsJobs); BPL bpl;
	printf("scene\tmode\treduce\treverse\twarm\tcache\tspeed\ttick\tvalidated\tdelivered\toblique\tactive\tadd\tpersist\tremove\tsolved\tpoints\tx\ty\tvx\tvy\twx\twy\tresidual\tmu\n");
	for (bool reduce : {false,true}) for (bool reverse : {false,true}) for (bool warm : {false,true}) for (bool cache : {false,true}) {
		for (auto m : {"observe","sensorB","massB","lateB","toggleB","rejectB","bodySensor","pulse"}) run("plate",m,reduce,reverse,warm,cache,0,bpl,ta,js);
		for (auto m : {"observe","brake","bounce","allSensors","bodySensor"}) for (float speed : {1.0f,3.0f,6.0f}) run("edge",m,reduce,reverse,warm,cache,speed,bpl,ta,js);
		for (auto scene : {"wide","grid","skip"}) for (auto m : {"observe","combine","listener","brake","belt","bounce","sensorB","massB","rejectB","bodySensor","allSensors","pulse"})
			for (float speed : {0.03f,0.45f,2.0f,5.0f}) run(scene,m,reduce,reverse,warm,cache,speed,bpl,ta,js);
	}
	UnregisterTypes(); delete Factory::sInstance;
}
