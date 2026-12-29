	// Same create and add calls as the modern test framework, also usable on v5.3.0.
	static Body &sReplayCreate(PhysicsTestContext &inContext, const BodyCreationSettings &inSettings, EActivation inActivation)
	{
		Body &body = *inContext.GetBodyInterface().CreateBody(inSettings);
		inContext.GetBodyInterface().AddBody(body.GetID(), inActivation);
		return body;
	}

	TEST_CASE("ReplaySlideOverUnevenTilesWithFreeRotation")
	{
		// A cylinder that can rotate slides over tiles whose tops differ by up to 1 mm. It rocks a little, so now and then the edge of the
		// next tile comes up while that side of the cylinder moves down. The contact with that tile must still act along the face of the
		// tile and not along the line between the two rounded edges, or the cylinder is thrown up by centimetres.
		PhysicsTestContext c;
		StaticCompoundShapeSettings floor;
		floor.SetEmbedded();
		for (int i = 0; i < 24; ++i)
			for (int j = 0; j < 5; ++j)
			{
				float h = i < 4? 0.0f : 0.001f * float((i * 7 + j * 13 + i * j * 5 + 42) % 17) / 16.0f;
				floor.AddShape(Vec3(0.25f * float(i), h - 0.5f, 0.25f * float(j - 2)), Quat::sIdentity(), new BoxShape(Vec3(0.125f, 0.5f, 0.125f), 0.05f));
			}
		c.CreateBody(&floor, RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, EMotionQuality::Discrete, Layers::NON_MOVING, EActivation::DontActivate);

		BodyCreationSettings settings(new CylinderShape(0.2f, 0.44f, 0.05f), RVec3(0.3f, 0.2f, 0), Quat::sIdentity(), EMotionType::Dynamic, Layers::MOVING);
		settings.mLinearVelocity = Vec3(3, 0, 0);
		settings.mLinearDamping = settings.mAngularDamping = settings.mFriction = settings.mRestitution = 0.0f;
		settings.mAllowSleeping = false;
		Body &body = sReplayCreate(c, settings, EActivation::Activate);
		float highest = 0.0f, slowest = 3.0f;
		for (int i = 0; i < 90; ++i)
		{
			c.SimulateSingleStep();
			highest = max(highest, float(body.GetPosition().GetY()) - 0.2f);
			slowest = min(slowest, body.GetLinearVelocity().GetX());
		}
		CHECK(highest < 0.003f); // The highest tile is at 1 mm
		CHECK(slowest > 2.9f);
	}

	TEST_CASE("ReplayClimbStepsWithTilesInAnyOrder")
	{
		// Three steps of 0.5 mm. The box lies on three levels at once while it climbs. The tile that it is about to climb has a tilted
		// contact normal, which must not be averaged with the level support of the other tiles, in whatever order the tiles are
		// added to the compound and however the box is turned.
		for (bool reverse : { false, true })
			for (float yaw : { 0.0f, 30.0f })
			{
				PhysicsTestContext c;
				StaticCompoundShapeSettings floor;
				floor.SetEmbedded();
				for (int i = 0; i < 4; ++i)
				{
					int tile = reverse? 3 - i : i;
					float x0 = tile == 0? -6.0f : 0.5f * float(tile - 1), x1 = tile == 3? 7.0f : 0.5f * float(tile);
					floor.AddShape(Vec3(0.5f * (x0 + x1), 0.0005f * float(tile) - 0.5f, 0), Quat::sIdentity(), new BoxShape(Vec3(0.5f * (x1 - x0), 0.5f, 2.0f), 0.05f));
				}
				c.CreateBody(&floor, RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, EMotionQuality::Discrete, Layers::NON_MOVING, EActivation::DontActivate);

				BodyCreationSettings settings(new BoxShape(Vec3(0.45f, 0.4f, 0.45f), 0.05f), RVec3(-1.375f, 0.4f, 0), Quat::sRotation(Vec3::sAxisY(), DegreesToRadians(yaw)), EMotionType::Dynamic, Layers::MOVING);
				settings.mAllowedDOFs = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY;
				settings.mLinearVelocity = Vec3(1.0f, 0, 0);
				settings.mLinearDamping = settings.mFriction = settings.mRestitution = 0.0f;
				settings.mAllowSleeping = false;
				Body &body = sReplayCreate(c, settings, EActivation::Activate);
				for (int i = 0; i < 600 && body.GetPosition().GetX() < 2.7f; ++i)
					c.SimulateSingleStep();
				CHECK(body.GetPosition().GetX() >= 2.7f);
				CHECK_APPROX_EQUAL(float(body.GetPosition().GetY()) - 0.4f, 0.0015f, 0.0001f);
			}
	}

	TEST_CASE("ReplaySlideOverSeamOnYawingPlatform")
	{
		// A level platform turning around Y does not move the support plane vertically.
		// Offset the centre from the axis and sample both sides of the seam.
		for (bool raised : { false, true })
		{
			PhysicsTestContext c;
			const float rise = raised? 0.0005f : 0.0f;
			StaticCompoundShapeSettings floor;
			floor.SetEmbedded();
			floor.AddShape(Vec3(-2, 0, 0), Quat::sIdentity(), new BoxShape(Vec3(2, 0.5f, 4), 0.05f));
			floor.AddShape(Vec3(2, rise, 0), Quat::sIdentity(), new BoxShape(Vec3(2, 0.5f, 4), 0.05f));
			Body &platform = c.CreateBody(&floor, RVec3::sZero(), Quat::sIdentity(), EMotionType::Kinematic, EMotionQuality::Discrete, Layers::MOVING, EActivation::Activate);
			platform.SetAngularVelocity(Vec3(0, -0.35f, 0));

			// With 5 cm of travel per tick these phases put the edge just off the face normal.
			float phase = raised? 0.5625f : 0.25f;
			Shape *shape = raised? static_cast<Shape *>(new BoxShape(Vec3::sReplicate(0.5f), 0.05f)) : new CylinderShape(0.5f, 0.5f, 0.05f);
			BodyCreationSettings settings(shape, RVec3(-0.8f - 0.05f * phase, 1, 0.125f), Quat::sIdentity(), EMotionType::Dynamic, Layers::MOVING);
			settings.mAllowedDOFs = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ;
			settings.mLinearVelocity = Vec3(3, 0, 0);
			settings.mLinearDamping = settings.mFriction = settings.mRestitution = 0.0f;
			settings.mAllowSleeping = false;
			Body &body = sReplayCreate(c, settings, EActivation::Activate);
			float peak = 0.0f;
			for (int i = 0; i < 36; ++i)
			{
				c.SimulateSingleStep();
				peak = max(peak, float(body.GetPosition().GetY()) - 1.0f);
			}
			Vec3 local = platform.GetRotation().Conjugated() * Vec3(body.GetPosition() - platform.GetPosition());
			CHECK(local.GetX() >= 0.8f);
			CHECK(peak < 0.001f);
			CHECK_APPROX_EQUAL(local.GetY() - 1.0f, rise, 0.0001f);
		}
	}

	TEST_CASE("ReplayShallowNormalClimbsStairWithoutLaunch")
	{
		// A cylinder moves diagonally over steps 0.5 mm high. At the second
		// step the tiny initial rise must not be averaged with the support.
		PhysicsTestContext c;
		StaticCompoundShapeSettings floor;
		floor.SetEmbedded();
		for (int i = 3; i >= 0; --i)
		{
			float x0 = i == 0? -6.0f : 0.5f * float(i - 1);
			float x1 = i == 3? 7.0f : 0.5f * float(i);
			floor.AddShape(Vec3(0.5f * (x0 + x1), 0.0005f * float(i) - 0.5f, 0), Quat::sIdentity(), new BoxShape(Vec3(0.5f * (x1 - x0), 0.5f, 8.0f), 0.05f));
		}
		c.CreateBody(&floor, RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, EMotionQuality::Discrete, Layers::NON_MOVING, EActivation::DontActivate);
		constexpr float cHeight = 0.455446184f;
		BodyCreationSettings settings(new CylinderShape(cHeight, 0.419484198f, 0.05f), RVec3(-1.73282385f, cHeight, -1.00044632f), Quat(0, 0.963080943f, 0, -0.269212067f), EMotionType::Dynamic, Layers::MOVING);
		settings.mAllowedDOFs = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ;
		settings.mLinearVelocity = Vec3(2.78637981f, 0, 1.6087172f);
		settings.mLinearDamping = settings.mAngularDamping = settings.mFriction = settings.mRestitution = 0.0f;
		settings.mAllowSleeping = false;
		Body &body = sReplayCreate(c, settings, EActivation::Activate);
		float peak = 0;
		for (int i = 0; i < 96; ++i)
		{
			c.SimulateSingleStep();
			peak = max(peak, float(body.GetPosition().GetY()) - cHeight);
		}
		CHECK(peak < 0.0025f);
		CHECK(body.GetPosition().GetX() > 2.5f);
		CHECK_APPROX_EQUAL(float(body.GetPosition().GetY()) - cHeight, 0.0015f, 0.0001f);
	}

	TEST_CASE("ReplayRestingTileSupportCapacity")
	{
		// Eight separate plates. Each can move only along Y and touches two parallel
		// tiles with a 0.5 mm height difference. One constraint per pair should suffice.
		PhysicsTestContext c(1.0f / 60.0f, 1, 0, 16, 64, 8);
		StaticCompoundShapeSettings floor;
		floor.SetEmbedded();
		Body *plates[8];
		for (int i = 0; i < 8; ++i)
		{
			const float x = 3.0f * float(i);
			for (float side : { -1.0f, 1.0f })
				floor.AddShape(Vec3(x + 0.5f * side, (side > 0.0f? 0.0005f : 0.0f) - 0.5f, 0), Quat::sIdentity(), new BoxShape(Vec3(0.5f, 0.5f, 1.0f), 0.025f));
			BodyCreationSettings settings(new BoxShape(Vec3(0.75f, 0.2f, 0.75f), 0.025f), RVec3(x, 0.2015f, 0), Quat::sIdentity(), EMotionType::Dynamic, Layers::MOVING);
			settings.mAllowedDOFs = EAllowedDOFs::TranslationY;
			settings.mAllowSleeping = false;
			plates[i] = &sReplayCreate(c, settings, EActivation::Activate);
		}
		c.CreateBody(&floor, RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, EMotionQuality::Discrete, Layers::NON_MOVING, EActivation::DontActivate);
		EPhysicsUpdateError errors = EPhysicsUpdateError::None;
		for (int i = 0; i < 10; ++i)
			errors |= c.SimulateSingleStep();
		CHECK(errors == EPhysicsUpdateError::None);
		for (Body *plate : plates)
			CHECK_APPROX_EQUAL(float(plate->GetPosition().GetY()), 0.2005f, 0.0001f);
	}

	TEST_CASE("ReplayLockedCylinderAcrossFlatSeams")
	{
		// A cylinder sliding diagonally across level tiles with rotation locked
		// should stay supported even as its trailing edge leaves a tile.
		PhysicsTestContext c;
		StaticCompoundShapeSettings floor;
		floor.SetEmbedded();
		for (int i = 3; i >= 0; --i)
		{
			float x0 = i == 0? -6.0f : 0.5f * float(i - 1);
			float x1 = i == 3? 7.0f : 0.5f * float(i);
			floor.AddShape(Vec3(0.5f * (x0 + x1), -0.5f, 0), Quat::sIdentity(), new BoxShape(Vec3(0.5f * (x1 - x0), 0.5f, 8.0f), 0.05f));
		}
		c.CreateBody(&floor, RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, EMotionQuality::Discrete, Layers::NON_MOVING, EActivation::DontActivate);
		constexpr float cHeight = 0.561765611f;
		BodyCreationSettings settings(new CylinderShape(cHeight, 0.320273191f, 0.05f), RVec3(-1.49883258f, cHeight, -0.865351439f), Quat(0, 0.939777970f, 0, -0.341785520f), EMotionType::Dynamic, Layers::MOVING);
		settings.mAllowedDOFs = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ;
		settings.mLinearVelocity = Vec3(2.51758671f, 0, 1.45352936f);
		settings.mLinearDamping = settings.mAngularDamping = settings.mFriction = settings.mRestitution = 0.0f;
		settings.mAllowSleeping = false;
		Body &body = sReplayCreate(c, settings, EActivation::Activate);
		float max_deviation = 0;
		for (int i = 0; i < 95; ++i)
		{
			c.SimulateSingleStep();
			max_deviation = max(max_deviation, abs(float(body.GetPosition().GetY()) - cHeight));
		}
		CHECK(body.GetPosition().GetX() > 2.4f);
		CHECK(max_deviation < 0.0001f);
	}


	TEST_CASE("ReplaySharpCylinderAtSplitFloorEdge")
	{
		// The nearest point on the next tile is on its rounded rim. At more than
		// 45 degrees the two faces chosen for clipping are sides, not the base
		// and top. Neither face should stop a body supported by the first tile.
		for (bool locked : { false, true })
			for (bool reverse : { false, true })
			{
				PhysicsTestContext c;
				StaticCompoundShapeSettings floor;
				floor.SetEmbedded();
				for (int i = 0; i < 2; ++i)
				{
					const bool narrow = (i == 1) != reverse;
					const float half_width = narrow? 1.0f / 12.0f : 2.0f;
					floor.AddShape(Vec3(narrow? half_width : -half_width, -0.5f, 0), Quat::sIdentity(), new BoxShape(Vec3(half_width, 0.5f, 2), narrow? 1.0f / 30.0f : 0.05f));
				}
				c.CreateBody(&floor, RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, EMotionQuality::Discrete, Layers::NON_MOVING, EActivation::DontActivate);
				BodyCreationSettings settings(new CylinderShape(0.5f, 0.4f, 0.0f), RVec3(-0.401f, 0.5f, 0), Quat::sIdentity(), EMotionType::Dynamic, Layers::MOVING);
				settings.mLinearVelocity = Vec3(0.9f, 0, 0);
				settings.mLinearDamping = settings.mAngularDamping = settings.mFriction = settings.mRestitution = 0.0f;
				if (locked)
					settings.mAllowedDOFs = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ;
				Body &body = sReplayCreate(c, settings, EActivation::Activate);
				CHECK(c.SimulateSingleStep() == EPhysicsUpdateError::None);
				CHECK_APPROX_EQUAL(body.GetLinearVelocity(), settings.mLinearVelocity, 1.0e-4f);
				CHECK_APPROX_EQUAL(body.GetAngularVelocity(), Vec3::sZero(), 1.0e-4f);
			}
	}

	TEST_CASE("ReplayUnsupportedRoundedLedge")
	{
		// The unrounded faces overlap in projection, but the rounded corners are separate.
		// At 2 m/s the original tangent closes but the minimum core spacing is 101.82 mm.
		for (bool reduce : { false, true })
			for (bool locked : { false, true })
				for (float speed : { -0.5f, 0.5f, 2.0f })
				{
					PhysicsTestContext c;
					PhysicsSettings physics = c.GetSystem()->GetPhysicsSettings();
					physics.mUseManifoldReduction = reduce;
					c.GetSystem()->SetPhysicsSettings(physics);
					sReplayCreate(c, BodyCreationSettings(new BoxShape(Vec3(0.5f, 0.5f, 1.0f), 0.05f), RVec3(0.5f, -0.4995f, 0), Quat::sIdentity(), EMotionType::Static, Layers::NON_MOVING), EActivation::DontActivate);
					BodyCreationSettings box(new BoxShape(Vec3::sReplicate(0.5f), 0.05f), RVec3(speed > 1.0f? -0.465f : -0.45f, 0.5f, 0), Quat::sIdentity(), EMotionType::Dynamic, Layers::MOVING);
					box.mLinearVelocity = Vec3(speed, 0, 0);
					box.mLinearDamping = box.mAngularDamping = box.mFriction = box.mRestitution = 0.0f;
					if (locked)
						box.mAllowedDOFs = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ;
					Body &body = sReplayCreate(c, box, EActivation::Activate);
					c.SimulateSingleStep();
					CHECK_APPROX_EQUAL(body.GetLinearVelocity(), box.mLinearVelocity + cGravity * c.GetDeltaTime(), 1.0e-5f);
					CHECK_APPROX_EQUAL(body.GetAngularVelocity(), Vec3::sZero(), 1.0e-5f);
				}
	}

	TEST_CASE("ReplayLinearCastParallelToRoundedFloor")
	{
		// A rounded-box cast parallel to a flat floor can report a tilted normal at first
		// contact. It must not block translation. A small upward step still must.
		for (float rise : { 0.0f, 0.001f, 0.005f })
		{
			PhysicsTestContext c;
			c.ZeroGravity();
			PhysicsSettings settings = c.GetSystem()->GetPhysicsSettings();
			settings.mLinearCastThreshold = 0.1f;
			settings.mLinearCastMaxPenetration = 0.0001f;
			c.GetSystem()->SetPhysicsSettings(settings);
			c.CreateBox(RVec3(2, -0.5f + rise, 0), Quat::sIdentity(), EMotionType::Static, EMotionQuality::Discrete, Layers::NON_MOVING, Vec3(2, 0.5f, 2), EActivation::DontActivate);
			BodyCreationSettings box(new BoxShape(Vec3::sReplicate(0.5f)), RVec3(-0.5f, 0.5f, 0), Quat::sIdentity(), EMotionType::Dynamic, Layers::MOVING);
			box.mMotionQuality = EMotionQuality::LinearCast;
			box.mAllowedDOFs = EAllowedDOFs::TranslationX | EAllowedDOFs::TranslationY | EAllowedDOFs::TranslationZ;
			box.mLinearVelocity = Vec3(9.75f, 0, 0);
			box.mFriction = box.mLinearDamping = 0.0f;
			Body &body = sReplayCreate(c, box, EActivation::Activate);
			CHECK(c.SimulateSingleStep() == EPhysicsUpdateError::None);
			if (rise == 0.0f)
			{
				CHECK(abs(body.GetLinearVelocity().GetY()) < 1.0e-4f);
				CHECK(abs(float(body.GetPosition().GetX()) - (-0.5f + 9.75f * c.GetDeltaTime())) < 1.0e-4f);
			}
			else
				CHECK(body.GetLinearVelocity().GetY() > 1.0f);
		}
	}
	TEST_CASE("ReplaySharpBoxCrossesSeamAboveLowerTile")
	{
		// The two tiles ahead are level. A tile 1 mm lower behind the box
		// must not turn the speculative hit on the next rounded edge into a ramp.
		PhysicsTestContext c;
		StaticCompoundShapeSettings floor;
		floor.SetEmbedded();
		for (int i = -1; i <= 1; ++i)
			floor.AddShape(Vec3(0.375f * float(i) - 0.1875f, i < 0? -0.501f : -0.5f, 0), Quat::sIdentity(), new BoxShape(Vec3(0.1875f, 0.5f, 1), 0.03f));
		c.CreateBody(&floor, RVec3::sZero(), Quat::sIdentity(), EMotionType::Static, EMotionQuality::Discrete, Layers::NON_MOVING, EActivation::DontActivate);

		BodyCreationSettings box(new BoxShape(Vec3::sReplicate(0.25f), 0.0f), RVec3(-0.251f, 0.25f, 0), Quat::sIdentity(), EMotionType::Dynamic, Layers::MOVING);
		box.mLinearVelocity = Vec3(5, 0, 0);
		box.mFriction = box.mRestitution = box.mLinearDamping = box.mAngularDamping = 0.0f;
		Body &body = sReplayCreate(c, box, EActivation::Activate);
		CHECK(c.SimulateSingleStep() == EPhysicsUpdateError::None);
		CHECK(abs(body.GetLinearVelocity().GetY()) < 0.01f);
		CHECK(body.GetLinearVelocity().GetX() > 4.99f);
	}
