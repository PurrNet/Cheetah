// Physics Constraints: what they leave free, where they stop, their springs and motors, and how they break

#include "Engine/StaticMeshActor.h"
#include "Held.h"
#include "PhysicsEngine/PhysicsConstraintActor.h"
#include "Scene.h"

using namespace Against;

namespace
{
	const TCHAR* const Its = TEXT("place turn Swing Swing2 Twist bBroken Breaks");
	using FJoint = UPhysicsConstraintComponent;

	void Swings(FJoint* Is, EAngularConstraintMotion Twist, EAngularConstraintMotion One, EAngularConstraintMotion Two, float Limit = 45)
	{
		Is->SetAngularTwistLimit(Twist, Limit);
		Is->SetAngularSwing1Limit(One, Limit);
		Is->SetAngularSwing2Limit(Two, Limit);
	}

	void Held(const FString& Name, double Seconds, const FString& Says, TFunction<void(AHeld&, FJoint*)> Set, const FVector& At = V(0, 0, 0))
	{
		Scene(Name, Seconds, Says, [=]
		{
			Watch(TEXT("box"), Put<AHeld>(At, [&](AHeld& Is) { Set(Is, Is.Joint); }), Its);
			Soft();
			Allow(TEXT("number"), 5, 3);
		});
	}
}

CASES(constraints)
{
	// Which way each is free, and which way an angle counts
	Held(TEXT("fixed"), 1, TEXT("A box held fast, which is thrown and spun."), [](AHeld& Is, FJoint* By)
	{
		Swings(By, ACM_Locked, ACM_Locked, ACM_Locked);
		Is.Speed = V(300, 200, 0);
		Is.Spin = V(90, 90, 90);
	});
	const TPair<const TCHAR*, FVector> Axes[] = { { TEXT("twist"), V(1, 0, 0) }, { TEXT("swing2"), V(0, 1, 0) }, { TEXT("swing1"), V(0, 0, 1) } };
	for (int32 i = 0; i < 3; i++)
	{
		const FVector Way = Axes[i].Value;
		const auto Only = [i](EAngularConstraintMotion Is, int32 At) { return At == i ? Is : ACM_Locked; };
		Held(FString(TEXT("free/")) + Axes[i].Key, 1, FString::Printf(TEXT("A hinge free in %s alone turns as it's spun."), Axes[i].Key), [=](AHeld& Is, FJoint* By)
		{
			Swings(By, Only(ACM_Free, 0), Only(ACM_Free, 2), Only(ACM_Free, 1));
			Is.Spin = Way * 90;
			Is.Body->GravityScale = 0;
		});
		for (const double Side : { 1, -1 })
		{
			Held(FString::Printf(TEXT("limited/%s_%s"), Axes[i].Key, Side > 0 ? TEXT("up") : TEXT("down")), 1.5, FString::Printf(TEXT("A hinge of 45 degrees in %s is spun against its end."), Axes[i].Key), [=](AHeld& Is, FJoint* By)
			{
				Swings(By, Only(ACM_Limited, 0), Only(ACM_Limited, 2), Only(ACM_Limited, 1));
				Is.Spin = Way * 90 * Side;
				Is.Body->GravityScale = 0;
			});
		}
	}
	for (const double Side : { 1, -1 })
	{
		Held(FString(TEXT("limited/offset_")) + (Side > 0 ? TEXT("up") : TEXT("down")), 2, TEXT("A hinge of 45 degrees whose Angular Rotation Offset turns its middle by 30 is spun against its end."), [=](AHeld& Is, FJoint* By)
		{
			Swings(By, ACM_Locked, ACM_Limited, ACM_Locked);
			By->ConstraintInstance.AngularRotationOffset = FRotator(0, 30, 0);
			Is.Spin = V(0, 0, 90 * Side);
			Is.Body->GravityScale = 0;
		});
	}
	Held(TEXT("free/all"), 1, TEXT("A ball joint at its middle spins on all axes."), [](AHeld& Is, FJoint* By) { Is.Spin = V(90, 60, 120); });
	Held(TEXT("limited/cone"), 1.5, TEXT("A ball joint limited to a cone is spun against its rim."), [](AHeld& Is, FJoint* By) { Swings(By, ACM_Limited, ACM_Limited, ACM_Limited, 30); Is.Spin = V(0, 90, 90); Is.Body->GravityScale = 0; });

	// Off its middle: doors and pendulums
	Held(TEXT("hangs/pendulum"), 1.2, TEXT("A box hangs on a ball joint 2 m to its side, and swings down."), [](AHeld& Is, FJoint* By) { By->SetRelativeLocation(V(-200, 0, 0)); });
	Held(TEXT("hangs/pendulum_for_long"), 5, TEXT("The same as it swings to and fro."), [](AHeld& Is, FJoint* By) { By->SetRelativeLocation(V(-200, 0, 0)); });
	Held(TEXT("hangs/hinge"), 1.2, TEXT("A box hangs on a hinge 2 m to its side."), [](AHeld& Is, FJoint* By) { By->SetRelativeLocation(V(-200, 0, 0)); Swings(By, ACM_Locked, ACM_Locked, ACM_Free); });
	Held(TEXT("hangs/door"), 2, TEXT("A door on a hinge at its edge is kicked, and stops at 60 degrees."), [](AHeld& Is, FJoint* By)
	{
		Is.Shape->SetBoxExtent(V(50, 5, 100));
		By->SetRelativeLocation(V(-50, 0, 0));
		Swings(By, ACM_Locked, ACM_Limited, ACM_Locked, 60);
		Is.Spin = V(0, 0, 60);
		Is.Speed = V(0, 50 * FMath::DegreesToRadians(60.0), 0); // As one that turns about its edge has it
	});
	Held(TEXT("hangs/door_spun"), 1, TEXT("A door on a hinge at its edge is spun about its own middle."), [](AHeld& Is, FJoint* By)
	{
		Is.Shape->SetBoxExtent(V(50, 5, 100));
		By->SetRelativeLocation(V(-50, 0, 0));
		Swings(By, ACM_Locked, ACM_Free, ACM_Locked);
		Is.Spin = V(0, 0, 120);
	});
	Held(TEXT("hangs/turned_frame"), 1.2, TEXT("A hinge whose component is turned: its axes are its own."), [](AHeld& Is, FJoint* By) { By->SetRelativeLocationAndRotation(V(-200, 0, 0), FRotator(0, 90, 0)); Swings(By, ACM_Free, ACM_Locked, ACM_Locked); });
	Held(TEXT("hangs/turned_box"), 1.2, TEXT("A box that is turned as it's made hangs on a ball joint to its side."), [](AHeld& Is, FJoint* By) { By->SetRelativeLocation(V(-200, 0, 0)); Is.SetActorRotation(FRotator(0, 30, 20)); });
	Held(TEXT("hangs/scaled_box"), 1.2, TEXT("A box twice as large hangs on a ball joint to its side."), [](AHeld& Is, FJoint* By) { By->SetRelativeLocation(V(-200, 0, 0)); Is.SetActorScale3D(V(2, 2, 2)); });

	// Along a line
	const auto Rail = [](FJoint* By, ELinearConstraintMotion How, float Limit)
	{
		Swings(By, ACM_Locked, ACM_Locked, ACM_Locked);
		By->SetLinearZLimit(How, Limit);
	};
	Held(TEXT("slides/free"), 1, TEXT("A box free along Z alone falls, whatever way it's thrown."), [=](AHeld& Is, FJoint* By) { Rail(By, LCM_Free, 0); Is.Speed = V(300, 200, 0); });
	Held(TEXT("slides/limited"), 1.5, TEXT("A box that may go 1 m along Z falls to its end."), [=](AHeld& Is, FJoint* By) { Rail(By, LCM_Limited, 100); });
	Held(TEXT("slides/limited_soft"), 2, TEXT("A box falls to an end that is soft."), [=](AHeld& Is, FJoint* By)
	{
		Rail(By, LCM_Limited, 100);
		By->ConstraintInstance.ProfileInstance.LinearLimit.bSoftConstraint = true;
		By->ConstraintInstance.ProfileInstance.LinearLimit.Stiffness = 200;
		By->ConstraintInstance.ProfileInstance.LinearLimit.Damping = 5;
	});
	Held(TEXT("slides/limited_soft_at_none"), 1.5, TEXT("A box falls to an end with Soft Constraint ticked and nothing else, which Unreal doesn't hold it at."), [=](AHeld& Is, FJoint* By)
	{
		Rail(By, LCM_Limited, 100);
		By->ConstraintInstance.ProfileInstance.LinearLimit.bSoftConstraint = true;
	});
	for (const bool bScales : { true, false })
	{
		Held(FString(TEXT("slides/limited_scaled")) + (bScales ? TEXT("") : TEXT("_apart")), 1.5, FString::Printf(TEXT("A box twice as large that may go 1 m along Z, which %s with it."), bScales ? TEXT("grows") : TEXT("doesn't grow")), [=](AHeld& Is, FJoint* By)
		{
			Rail(By, LCM_Limited, 100);
			By->ConstraintInstance.bScaleLinearLimits = bScales;
			Is.SetActorScale3D(V(2, 2, 2));
		});
	}
	Held(TEXT("slides/rope"), 2, TEXT("A box on a rope of 1 m, limited on all three axes, is thrown."), [](AHeld& Is, FJoint* By)
	{
		By->SetLinearXLimit(LCM_Limited, 100);
		By->SetLinearYLimit(LCM_Limited, 100);
		By->SetLinearZLimit(LCM_Limited, 100);
		Swings(By, ACM_Free, ACM_Free, ACM_Free);
		Is.Speed = V(300, 0, 0);
	});
	Held(TEXT("slides/two_axes"), 1, TEXT("A box free along X and Y slides on a plane."), [](AHeld& Is, FJoint* By) { Swings(By, ACM_Locked, ACM_Locked, ACM_Locked); By->SetLinearXLimit(LCM_Free, 0); By->SetLinearYLimit(LCM_Free, 0); Is.Speed = V(300, 200, 100); });

	// Springs and motors. By acceleration, as Unreal's own default is, and by force
	for (const bool bAcceleration : { true, false })
	{
		const TCHAR* const By = bAcceleration ? TEXT("acceleration") : TEXT("force");
		const float More = bAcceleration ? 1 : 10; // What a force needs for a box of 10 kg
		Held(FString(TEXT("spring/line_by_")) + By, 2, FString::Printf(TEXT("A box on a spring along Z, by %s."), By), [=](AHeld& Is, FJoint* On)
		{
			Rail(On, LCM_Free, 0);
			On->SetLinearDriveAccelerationMode(bAcceleration);
			On->SetLinearPositionDrive(false, false, true);
			On->SetLinearDriveParams(100 * More, 0, 0);
		});
		Held(FString(TEXT("spring/line_damped_by_")) + By, 2, FString::Printf(TEXT("A box on a damped spring along Z whose target is moved, by %s."), By), [=](AHeld& Is, FJoint* On)
		{
			Rail(On, LCM_Free, 0);
			On->SetLinearDriveAccelerationMode(bAcceleration);
			On->SetLinearPositionDrive(false, false, true);
			On->SetLinearVelocityDrive(false, false, true);
			On->SetLinearDriveParams(200 * More, 10 * More, 0);
			Is.Work = EWork::Target;
			Is.Body->GravityScale = 0;
		});
		Held(FString(TEXT("spring/turns_by_")) + By, 2, FString::Printf(TEXT("A spring turns a box to 60 degrees, by %s."), By), [=](AHeld& Is, FJoint* On)
		{
			On->SetAngularDriveAccelerationMode(bAcceleration);
			On->SetAngularDriveMode(EAngularDriveMode::SLERP);
			On->SetOrientationDriveSLERP(true);
			On->SetAngularVelocityDriveSLERP(true);
			On->SetAngularDriveParams(bAcceleration ? 100 : 2000000, bAcceleration ? 10 : 200000, 0);
			Is.Work = EWork::Looks;
			Is.Body->GravityScale = 0;
		});
		Held(FString(TEXT("spring/hinge_by_")) + By, 2, FString::Printf(TEXT("A spring turns a hinge to 60 degrees, by %s."), By), [=](AHeld& Is, FJoint* On)
		{
			Swings(On, ACM_Locked, ACM_Free, ACM_Locked);
			On->SetAngularDriveAccelerationMode(bAcceleration);
			On->SetAngularDriveMode(EAngularDriveMode::TwistAndSwing);
			On->SetOrientationDriveTwistAndSwing(false, true);
			On->SetAngularVelocityDriveTwistAndSwing(false, true);
			On->SetAngularDriveParams(bAcceleration ? 100 : 2000000, bAcceleration ? 10 : 200000, 0);
			Is.Work = EWork::Looks;
			Is.Body->GravityScale = 0;
		});
		Held(FString(TEXT("motor/line_by_")) + By, 2, FString::Printf(TEXT("A motor drives a box along Z, and is then sped up, by %s."), By), [=](AHeld& Is, FJoint* On)
		{
			Rail(On, LCM_Free, 0);
			On->SetLinearDriveAccelerationMode(bAcceleration);
			On->SetLinearVelocityDrive(false, false, true);
			On->SetLinearDriveParams(0, 20 * More, 0);
			On->SetLinearVelocityTarget(V(0, 0, 100));
			Is.Work = EWork::SlidesFast;
			Is.Body->GravityScale = 0;
		});
		for (int32 i = 0; i < 3; i++)
		{
			Held(FString::Printf(TEXT("motor/%s_by_%s"), Axes[i].Key, By), 1.5, FString::Printf(TEXT("A motor turns a box about its %s, by %s."), Axes[i].Key, By), [=](AHeld& Is, FJoint* On)
			{
				Swings(On, i == 0 ? ACM_Free : ACM_Locked, i == 2 ? ACM_Free : ACM_Locked, i == 1 ? ACM_Free : ACM_Locked);
				On->SetAngularDriveAccelerationMode(bAcceleration);
				On->SetAngularDriveMode(EAngularDriveMode::TwistAndSwing);
				On->SetAngularVelocityDriveTwistAndSwing(i == 0, i != 0);
				On->SetAngularDriveParams(0, bAcceleration ? 20 : 400000, 0);
				On->SetAngularVelocityTarget(Axes[i].Value * 0.25);
				Is.Body->GravityScale = 0;
			});
		}
	}
	Held(TEXT("spring/moved_as_it_lies"), 2, TEXT("The target of a spring is moved a second after its box came to lie still."), [=](AHeld& Is, FJoint* On)
	{
		Rail(On, LCM_Free, 0);
		On->SetLinearPositionDrive(false, false, true);
		On->SetLinearVelocityDrive(false, false, true);
		On->SetLinearDriveParams(200, 10, 0);
		Is.Work = EWork::Target;
		Is.WorkAt = 60;
		Is.bWakes = false;
		Is.Body->GravityScale = 0;
	});
	// Each with no force to spare: how strong it is, near and far
	Held(TEXT("motor/line_weak"), 3, TEXT("A motor of a limited force lifts a box along Z, for three seconds."), [=](AHeld& Is, FJoint* On)
	{
		Rail(On, LCM_Free, 0);
		On->SetLinearVelocityDrive(false, false, true);
		On->SetLinearDriveAccelerationMode(false);
		On->SetLinearDriveParams(0, 1000, 12000);
		On->SetLinearVelocityTarget(V(0, 0, 200));
	});
	Held(TEXT("motor/line_against_gravity"), 3, TEXT("A motor holds up a box as well as it can, for three seconds."), [=](AHeld& Is, FJoint* On)
	{
		Rail(On, LCM_Free, 0);
		On->SetLinearVelocityDrive(false, false, true);
		On->SetLinearDriveAccelerationMode(false);
		On->SetLinearDriveParams(0, 50, 0);
	});
	Held(TEXT("motor/turns_weak"), 2, TEXT("A motor of a limited torque spins a box up."), [=](AHeld& Is, FJoint* On)
	{
		Swings(On, ACM_Locked, ACM_Free, ACM_Locked);
		On->SetAngularDriveAccelerationMode(false);
		On->SetAngularDriveMode(EAngularDriveMode::TwistAndSwing);
		On->SetAngularVelocityDriveTwistAndSwing(false, true);
		On->SetAngularDriveParams(0, 1e7f, 50000);
		On->SetAngularVelocityTarget(V(0, 0, 2));
		Is.Body->GravityScale = 0;
	});

	// Between two
	Scene(TEXT("two/on_another_body"), 1, TEXT("A box hangs on another that code would move, which stands still."), []
	{
		ACrate* Top = Put<ACrate>(V(0, 0, 200), [](ACrate& Is) { Is.Body->Type = EPurrBodyType::Kinematic; });
		AHeld* Box = Put<AHeld>(V(100, 0, 0), [Top](AHeld& Is) { Is.Joint->SetRelativeLocation(V(-100, 0, 100)); Is.Joint->ConstraintActor2 = Top; Is.Joint->SetConstrainedComponents(Is.Shape, NAME_None, Top->Shape, NAME_None); });
		Watch(TEXT("box"), Box, TEXT("place turn"));
		Soft();
	});
	for (const int32 Far : { 0, 100, 300 })
	{
		Scene(FString::Printf(TEXT("two/slides_in_a_frame_%d"), Far), 2, FString::Printf(TEXT("A sliding door is driven open against its end, by a constraint to a frame that is %d cm away."), Far), [Far]
		{
			ACrate* Frame = Far ? Put<ACrate>(V(0, Far, 0), [](ACrate& Is) { Is.Body->Type = EPurrBodyType::Kinematic; }) : nullptr;
			Watch(TEXT("door"), Put<AHeld>(V(0, 0, 0), [Frame](AHeld& Is)
			{
				Is.Shape->SetBoxExtent(V(20, 20, 20));
				Swings(Is.Joint, ACM_Locked, ACM_Locked, ACM_Locked);
				Is.Joint->SetLinearXLimit(LCM_Limited, 100);
				Is.Joint->SetLinearPositionDrive(true, false, false);
				Is.Joint->SetLinearVelocityDrive(true, false, false);
				Is.Joint->SetLinearDriveAccelerationMode(false);
				Is.Joint->SetLinearDriveParams(400, 40, 0);
				Is.Joint->SetLinearPositionTarget(V(-150, 0, 0));
				if (Frame) { Is.Joint->ConstraintActor2 = Frame; Is.Joint->SetConstrainedComponents(Is.Shape, NAME_None, Frame->Shape, NAME_None); }
			}), TEXT("place turn"));
			Soft();
		});
	}
	Scene(TEXT("two/chain"), 0.9, TEXT("Three boxes hang on each other and swing."), []
	{
		ACrate* Last = nullptr;
		for (int32 i = 0; i < 3; i++)
		{
			AHeld* One = Put<AHeld>(V(150 * i, 0, 0), [&](AHeld& Is)
			{
				Is.Joint->SetRelativeLocation(V(-75, 0, 0));
				if (Last) { Is.Joint->ConstraintActor2 = Last; Is.Joint->SetConstrainedComponents(Is.Shape, NAME_None, Last->Shape, NAME_None); }
			});
			Last = One;
			Watch(FString::Printf(TEXT("box%d"), i), One, TEXT("place"));
		}
		Soft();
	});
	Scene(TEXT("two/heavy_on_light"), 1.5, TEXT("A box of 100 kg hangs under one of 1 kg, which hangs on the world."), []
	{
		AHeld* Light = Put<AHeld>(V(0, 0, 0), [](AHeld& Is) { Is.Body->Mass = 1; Is.Joint->SetRelativeLocation(V(0, 0, 100)); });
		AHeld* Heavy = Put<AHeld>(V(0, 0, -200), [Light](AHeld& Is) { Is.Body->Mass = 100; Is.Speed = V(200, 0, 0); Is.Joint->SetRelativeLocation(V(0, 0, 100)); Is.Joint->ConstraintActor2 = Light; Is.Joint->SetConstrainedComponents(Is.Shape, NAME_None, Light->Shape, NAME_None); });
		Watch(TEXT("light"), Light, TEXT("place"));
		Watch(TEXT("heavy"), Heavy, TEXT("place"));
		Soft();
	});

	// One that is an Actor of the level's own, which holds a box to the world
	const auto Placed = [](const TCHAR* Name, double Seconds, const TCHAR* Says, TFunction<void(APhysicsConstraintActor&, FJoint*)> Set)
	{
		Scene(Name, Seconds, Says, [=]
		{
			ACrate* Box = Put<ACrate>(V(0, 0, 0));
			Put<APhysicsConstraintActor>(V(100, 0, 0), [&](APhysicsConstraintActor& Is)
			{
				FJoint* By = Is.GetConstraintComp();
				By->ConstraintActor1 = Box;
				By->SetConstrainedComponents(Box->Shape, NAME_None, nullptr, NAME_None);
				Swings(By, ACM_Locked, ACM_Locked, ACM_Locked);
				Set(Is, By);
			});
			Watch(TEXT("box"), Box, TEXT("place turn"));
			Soft();
		});
	};
	Placed(TEXT("placed/fixed"), 1, TEXT("A box is held fast by a constraint to its side."), [](APhysicsConstraintActor& Is, FJoint* By) {});
	Placed(TEXT("placed/fixed_offset"), 1, TEXT("The same, whose Angular Rotation Offset turns it by 30 degrees about the constraint."), [](APhysicsConstraintActor& Is, FJoint* By)
	{
		By->ConstraintInstance.AngularRotationOffset = FRotator(0, 30, 0);
	});
	Placed(TEXT("placed/slides_scaled"), 1.5, TEXT("A box falls 1 m along a constraint that is an Actor twice as large."), [](APhysicsConstraintActor& Is, FJoint* By)
	{
		By->SetLinearZLimit(LCM_Limited, 100);
		Is.SetActorScale3D(V(2, 2, 2));
	});

	// Code changes one, and breaks it
	Held(TEXT("breaks/by_code"), 1, TEXT("A pendulum is let go of by Break Constraint."), [](AHeld& Is, FJoint* By) { By->SetRelativeLocation(V(-200, 0, 0)); Is.Work = EWork::Break; });
	Held(TEXT("breaks/by_weight"), 1, TEXT("A constraint that holds hardly anything breaks under a box's weight."), [](AHeld& Is, FJoint* By) { By->SetLinearBreakable(true, 100); });
	Held(TEXT("breaks/holds"), 1, TEXT("A constraint that may break holds a box's weight."), [](AHeld& Is, FJoint* By) { By->SetLinearBreakable(true, 1e7f); });
	Held(TEXT("breaks/weakened"), 1, TEXT("A constraint is made to break as it holds a box."), [](AHeld& Is, FJoint* By) { Is.Work = EWork::Weaken; });
	Held(TEXT("breaks/weakened_as_it_lies"), 2, TEXT("A constraint is made to break a second after its box came to lie still."), [](AHeld& Is, FJoint* By) { Is.Work = EWork::Weaken; Is.WorkAt = 60; Is.bWakes = false; });
	Held(TEXT("breaks/by_a_turn"), 1, TEXT("A constraint that breaks by a torque holds a box out to its side."), [](AHeld& Is, FJoint* By) { By->SetRelativeLocation(V(-200, 0, 0)); Swings(By, ACM_Locked, ACM_Locked, ACM_Locked); By->SetAngularBreakable(true, 1000); });
	Held(TEXT("changed/new_limit"), 2, TEXT("A pendulum on a hinge that turns gets a limit as it goes."), [](AHeld& Is, FJoint* By) { Swings(By, ACM_Locked, ACM_Free, ACM_Locked); Is.Spin = V(0, 0, 60); Is.Work = EWork::NewLimit; Is.Body->GravityScale = 0; });
	Held(TEXT("changed/drive_off"), 1.5, TEXT("The spring that holds a box is turned off."), [=](AHeld& Is, FJoint* By) { Rail(By, LCM_Free, 0); By->SetLinearPositionDrive(false, false, true); By->SetLinearDriveParams(500, 50, 0); Is.Work = EWork::Off; });
	Held(TEXT("changed/unlocked"), 1.5, TEXT("A box held fast is let go along X as it's thrown that way."), [](AHeld& Is, FJoint* By) { Swings(By, ACM_Locked, ACM_Locked, ACM_Locked); Is.Work = EWork::Unlock; Is.Speed = V(100, 0, 0); });
}
