// Rigid bodies: how they fall, bounce, slide, turn and are pushed, and those that code moves

#include "Bodies.h"
#include "Engine/StaticMeshActor.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Scene.h"
#include "Tops.h"

using namespace Against;

namespace
{
	const TCHAR* const How[] = { TEXT("average"), TEXT("min"), TEXT("multiply"), TEXT("max") }; // As EFrictionCombineMode has them

	// One in the air that is pushed: nothing but the laws of motion in it
	void InTheAir() // Unreal takes a tick in one step and the match in four: a few centimeters of a fall
	{
		Allow(TEXT("place"), 5);
	}
	void Pushed(const TCHAR* Name, EPush Push, const FString& Says, TFunction<void(APushed&)> Set = {})
	{
		Scene(FString(TEXT("pushed/")) + Name, 0.7, Says, [Push, Set]
		{
			Watch(TEXT("box"), Put<APushed>(V(0, 0, 0), [&](APushed& One) { One.Push = Push; if (Set) Set(One); }), TEXT("place turn Goes Turns Weighs bAwake bSimulates"));
			InTheAir();
		});
	}
	// On a floor that nothing bounces off: how a box bounces hangs on what its corners do first
	void Falls(const TCHAR* Name, double Seconds, const FString& Says, void (*Make)())
	{
		Scene(Name, Seconds, Says, [Make]
		{
			Floor(Material(0.7f, 0));
			Make();
			Soft();
		});
	}
	template <typename T>
	T* Drop(const TCHAR* Name, const FVector& At, const FRotator& Turn = FRotator::ZeroRotator, const FVector& Size = FVector::OneVector)
	{
		T* One = Put<T>(At, Turn, Size);
		One->Shape->SetPhysMaterialOverride(Material(0.7f, 0));
		Watch(Name, One, TEXT("place turn size"));
		return One;
	}
	void Slides(const FString& Name, const FString& Says, float Speed, UPhysicalMaterial* (*Its)(), UPhysicalMaterial* (*Floors)())
	{
		Scene(Name, 2, Says, [=]
		{
			Floor(Floors(), 6000);
			APushed* One = Put<APushed>(V(-500, 0, 50), [=](APushed& Is) { Is.Speed = V(Speed, 0, 0); Is.Shape->SetPhysMaterialOverride(Its()); });
			Watch(TEXT("box"), One, TEXT("place turn"));
			Soft();
			Allow(TEXT("turn"), 8, 3);
		});
	}

	// How a Physical Material combines with another's: each Combine Mode, one whose Override box is off, and no material
	struct FWay { const TCHAR* Name; int32 By; bool bOff; };
	const FWay Ways[] = { { TEXT("none"), -1, false }, { TEXT("off"), 3, true }, { TEXT("average"), 0, false }, { TEXT("min"), 1, false }, { TEXT("multiply"), 2, false }, { TEXT("max"), 3, false } };
	UPhysicalMaterial* That(const FWay& Way, float Friction, float Bounce)
	{
		if (Way.By < 0) return nullptr;
		UPhysicalMaterial* Made = Material(Friction, Bounce, Way.By, Way.By);
		Made->bOverrideFrictionCombineMode = Made->bOverrideRestitutionCombineMode = !Way.bOff;
		return Made;
	}
}

CASES(bodies)
{
	Falls(TEXT("falls/ball"), 2, TEXT("A ball of 1 kg falls 3 m onto a floor."), [] { Drop<ABall>(TEXT("ball"), V(0, 0, 350)); });
	Falls(TEXT("falls/box"), 2, TEXT("A box falls 3 m, flat, onto a floor."), [] { Drop<ACrate>(TEXT("box"), V(0, 0, 350)); });
	Scene(TEXT("falls/not_into_the_floor"), 2, TEXT("A box falls 3 m, flat, onto a floor, and goes no deeper than it."), []
	{
		Floor(Material(0.7f, 0));
		Drop<ACrate>(TEXT("box"), V(0, 0, 350));
		Allow(TEXT("place"), 3, 2);
	});
	Falls(TEXT("falls/box_on_its_edge"), 2, TEXT("A box lets itself down from its edge onto a side."), [] { Drop<ACrate>(TEXT("box"), V(0, 0, 70), FRotator(30, 0, 0)); });
	Falls(TEXT("falls/capsule"), 3, TEXT("A capsule that leans falls over."), [] { Drop<APill>(TEXT("pill"), V(0, 0, 100), FRotator(15, 0, 0)); });
	Falls(TEXT("falls/stack"), 2, TEXT("Three boxes stand on each other."), [] { for (int32 i = 0; i < 3; i++) Drop<ACrate>(*FString::Printf(TEXT("box%d"), i), V(0, 0, 50 + 100 * i)); });
	Falls(TEXT("falls/scaled"), 2, TEXT("A box twice as large, and one as large as 1, 2, 0.5, fall."), []
	{
		Drop<ACrate>(TEXT("large"), V(-300, 0, 300), FRotator::ZeroRotator, V(2, 2, 2));
		Drop<ACrate>(TEXT("uneven"), V(300, 0, 300), FRotator::ZeroRotator, V(1, 2, 0.5));
	});
	Falls(TEXT("falls/scaled_shapes"), 2, TEXT("A ball and a capsule in an uneven scale fall: Unreal takes the smallest side."), []
	{
		Drop<ABall>(TEXT("ball"), V(-300, 0, 300), FRotator::ZeroRotator, V(1, 2, 3));
		Drop<APill>(TEXT("pill"), V(300, 0, 300), FRotator::ZeroRotator, V(2, 1, 1.5));
	});
	Falls(TEXT("falls/mirrored"), 2, TEXT("A box in a mirrored scale falls."), [] { Drop<ACrate>(TEXT("box"), V(0, 0, 300), FRotator::ZeroRotator, V(-1, 1, 1)); });
	Scene(TEXT("falls/box_that_bounces"), 2, TEXT("A box falls 3 m, flat, and bounces: with the material that everything has."), []
	{
		Floor();
		Watch(TEXT("box"), Put<ACrate>(V(0, 0, 350)), TEXT("place turn"));
		Soft();
	});
	Scene(TEXT("falls/undamped"), 3, TEXT("A box with no damping falls for three seconds."), []
	{
		Watch(TEXT("box"), Put<ACrate>(V(0, 0, 0), [](ACrate& One) { One.Body->LinearDamping = 0; }), TEXT("place"));
		InTheAir();
	});
	Scene(TEXT("falls/slowed"), 3, TEXT("A box with a damping of 2 falls for three seconds, as something with a parachute."), []
	{
		Watch(TEXT("box"), Put<ACrate>(V(0, 0, 0), [](ACrate& One) { One.Body->LinearDamping = 2; }), TEXT("place"));
		InTheAir();
	});
	Scene(TEXT("falls/asleep"), 1, TEXT("Boxes in the air with Start Awake off: one is left alone, one is pushed and one is hit by a ball."), []
	{
		const auto Hangs = [](const TCHAR* Name, double X)
		{
			ACrate* One = Put<ACrate>(V(X, 0, 0), [](ACrate& Is) { Is.Body->bStartAwake = false; });
			Watch(Name, One, TEXT("place"));
			return One;
		};
		Hangs(TEXT("alone"), 0);
		ACrate* Pushed = Hangs(TEXT("pushed"), 400);
		Put<AShover>(V(0, 0, 0), [Pushed](AShover& One) { One.On = Pushed; });
		Hangs(TEXT("hit"), -400);
		Watch(TEXT("ball"), Put<ABall>(V(-400, 0, 200)), TEXT("place"));
		Soft();
	});
	Scene(TEXT("falls/no_gravity"), 1, TEXT("A box without gravity goes straight on."), []
	{
		Watch(TEXT("box"), Put<APushed>(V(0, 0, 0), [](APushed& One) { One.Body->GravityScale = 0; One.Speed = V(300, 100, 50); }), TEXT("place Goes"));
	});
	Falls(TEXT("falls/on_a_parent"), 1.5, TEXT("A body attached to an Actor that is off and turned falls from where it is."), []
	{
		Hang(Drop<ACrate>(TEXT("box"), V(100, 0, 300)), Empty(V(300, 0, 100), FRotator(0, 90, 0), V(2, 2, 2)));
	});
	Falls(TEXT("falls/on_a_simulated_parent"), 1.5, TEXT("A body attached to a body that code moves is let go of."), []
	{
		ACrate* One = Drop<ACrate>(TEXT("box"), V(200, 0, 300));
		ASlab* Under = Put<ASlab>(V(-300, 0, 300), [](ASlab& Is) { Is.Speed = V(0, 200, 0); });
		Hang(One, Under);
		Watch(TEXT("slab"), Under, TEXT("place"));
	});

	// Bounce and friction
	for (const float Bounce : { 0.0f, 0.3f, 0.6f, 1.0f })
	{
		Scene(FString::Printf(TEXT("bounces/of_%d"), FMath::RoundToInt(Bounce * 10)), 3, FString::Printf(TEXT("A ball of a bounce of %.1f falls on a floor of the same."), Bounce), [Bounce]
		{
			Floor(Material(0.5f, Bounce));
			Watch(TEXT("ball"), Put<ABall>(V(0, 0, 350), [Bounce](ABall& One) { One.Shape->SetPhysMaterialOverride(Material(0.5f, Bounce)); }), TEXT("place"));
			Soft();
		});
	}
	for (int32 By = 0; By < 4; By++)
	{
		Scene(FString::Printf(TEXT("bounces/by_%s"), How[By]), 1.5, FString::Printf(TEXT("A ball that bounces 0.9 on a floor of 0.2, both of which combine by %s."), How[By]), [By]
		{
			Floor(Material(0.5f, 0.2f, By, By));
			Watch(TEXT("ball"), Put<ABall>(V(0, 0, 350), [By](ABall& One) { One.Shape->SetPhysMaterialOverride(Material(0.5f, 0.9f, By, By)); }), TEXT("place"));
			Soft();
		});
		Scene(FString::Printf(TEXT("slides/by_%s"), How[By]), 2, FString::Printf(TEXT("A box of a friction of 0.8 slides on a floor of 0.2, both of which combine by %s."), How[By]), [By]
		{
			Floor(Material(0.2f, 0, By, By), 6000);
			Watch(TEXT("box"), Put<APushed>(V(-500, 0, 50), [By](APushed& One) { One.Speed = V(600, 0, 0); One.Shape->SetPhysMaterialOverride(Material(0.8f, 0, By, By)); }), TEXT("place turn"));
			Soft();
		});
	}
	// Every pair of them: what slides or falls has one, and floors side by side have the others
	for (const FWay& Its : Ways)
	{
		Scene(FString(TEXT("slides/pairs_")) + Its.Name, 2, FString::Printf(TEXT("Boxes of a friction of 0.8 that combines so: %s, slide on floors of 0.2 with each."), Its.Name), [Its]
		{
			for (int32 Lane = 0; Lane < 6; Lane++)
			{
				Block(TEXT("Cube"), V(0, 300 * Lane, -50), V(6000, 200, 100), FRotator::ZeroRotator, That(Ways[Lane], 0.2f, 0));
				Watch(FString(TEXT("on_")) + Ways[Lane].Name, Put<APushed>(V(-500, 300 * Lane, 50), [Its](APushed& One) { One.Speed = V(600, 0, 0); if (UPhysicalMaterial* Has = That(Its, 0.8f, 0)) One.Shape->SetPhysMaterialOverride(Has); }), TEXT("place"));
			}
			Soft();
		});
		Scene(FString(TEXT("bounces/pairs_")) + Its.Name, 1.5, FString::Printf(TEXT("Balls that bounce 0.9, which combines so: %s, fall on floors of 0.2 with each."), Its.Name), [Its]
		{
			for (int32 Lane = 0; Lane < 6; Lane++)
			{
				Block(TEXT("Cube"), V(0, 300 * Lane, -50), V(200, 200, 100), FRotator::ZeroRotator, That(Ways[Lane], 0.5f, 0.2f));
				Watch(FString(TEXT("on_")) + Ways[Lane].Name, Put<ABall>(V(0, 300 * Lane, 350), [Its](ABall& One) { if (UPhysicalMaterial* Has = That(Its, 0.5f, 0.9f)) One.Shape->SetPhysMaterialOverride(Has); }), TEXT("place"));
			}
			Soft();
		});
	}
	Scene(TEXT("bounces/default"), 2, TEXT("A ball and a floor of Unreal's own default material, dropped from 3 m."), []
	{
		Floor();
		Watch(TEXT("ball"), Put<ABall>(V(0, 0, 350)), TEXT("place"));
		Allow(TEXT("place"), 2, 2);
	});
	Scene(TEXT("bounces/at_an_angle"), 2, TEXT("A spinning ball bounces off at an angle, and its spin turns it."), []
	{
		Floor(Material(0.8f, 0.7f), 6000);
		Watch(TEXT("ball"), Put<AThrownBall>(V(-400, 0, 250), [](AThrownBall& One) { One.Speed = V(300, 0, 0); One.Spin = V(360, 0, 0); One.Shape->SetPhysMaterialOverride(Material(0.8f, 0.7f)); }), TEXT("place"));
		Allow(TEXT("place"), 15, 3);
	});
	struct FThrown { const TCHAR* Name; const TCHAR* Says; double Seconds; float Across; FVector From, Speed, Spin; };
	for (const FThrown& Thrown : {
		FThrown{ TEXT("at_rough_floor"), TEXT("A ball thrown at a floor they rub on bounces twice, slowed and turned by each."), 1.2, 1, V(-400, 0, 150), V(1600, 0, -300), V(0, 0, 0) },
		FThrown{ TEXT("fast_at_rough_floor"), TEXT("A ball of 25 cm at 21 m/s bounces, and turns the way the floor drags it."), 0.8, 0.5f, V(-400, 0, 60), V(2000, 0, -650), V(0, 0, 0) },
		FThrown{ TEXT("with_backspin"), TEXT("A ball thrown with a backspin of 1100 degrees a second bounces back."), 1.2, 1, V(0, 0, 150), V(300, 0, -400), V(0, -1100, 0) } })
	{
		Scene(FString(TEXT("bounces/thrown_")) + Thrown.Name, Thrown.Seconds, Thrown.Says, [Thrown]
		{
			Floor(Material(0.4f, 0.6f), 6000);
			AThrownBall* One = Put<AThrownBall>(Thrown.From, FRotator::ZeroRotator, FVector(Thrown.Across));
			One->Speed = Thrown.Speed;
			One->Spin = Thrown.Spin;
			One->Shape->SetPhysMaterialOverride(Material(0.4f, 0.6f));
			Watch(TEXT("ball"), One, TEXT("place Turns"));
			Allow(TEXT("place"), 30, 3);
			Allow(TEXT("number"), 250, 3);
		});
	}
	Slides(TEXT("slides/smooth"), TEXT("A box slides on a floor with no friction."), 500, [] { return Material(0, 0); }, [] { return Material(0, 0); });
	Slides(TEXT("slides/rough"), TEXT("A box slides on a floor, both of a friction of 0.7."), 500, [] { return Material(0.7f, 0); }, [] { return Material(0.7f, 0); });
	Slides(TEXT("slides/half"), TEXT("A box of a friction of 0 slides on a floor of 0.6."), 500, [] { return Material(0, 0); }, [] { return Material(0.6f, 0); });
	Slides(TEXT("slides/very_rough"), TEXT("A box of a friction of 1.5 slides on a floor of the same."), 500, [] { return Material(1.5f, 0); }, [] { return Material(1.5f, 0); });
	for (const int32 Degrees : { 10, 25, 35 })
	{
		Scene(FString::Printf(TEXT("slides/slope_%d"), Degrees), 2, FString::Printf(TEXT("A box of a friction of 0.5 on a slope of %d degrees of the same."), Degrees), [Degrees]
		{
			const FRotator Turn(Degrees, 0, 0);
			Block(TEXT("Cube"), Turn.RotateVector(V(0, 0, -50)), V(3000, 1000, 100), Turn, Material(0.5f, 0));
			Watch(TEXT("box"), Put<ACrate>(Turn.RotateVector(V(500, 0, 50)), [&](ACrate& One) { One.SetActorRotation(Turn); One.Shape->SetPhysMaterialOverride(Material(0.5f, 0)); }), TEXT("place turn"));
			Soft();
		});
	}
	Scene(TEXT("rolls/slope"), 2, TEXT("A ball rolls down a slope of 15 degrees."), []
	{
		const FRotator Turn(15, 0, 0);
		Block(TEXT("Cube"), Turn.RotateVector(V(0, 0, -50)), V(3000, 1000, 100), Turn);
		Watch(TEXT("ball"), Put<ABall>(Turn.RotateVector(V(500, 0, 50))), TEXT("place turn"));
		Soft();
		Allow(TEXT("turn"), 10, 3);
	});
	Scene(TEXT("rolls/stops"), 3, TEXT("A ball with angular damping comes to a stop on a floor."), []
	{
		Floor(nullptr, 6000);
		Watch(TEXT("ball"), Put<ABall>(V(-300, 0, 80), [](ABall& One) { One.Body->AngularDamping = 1; One.Body->LinearDamping = 0.5f; }), TEXT("place turn"));
		Soft();
	});

	// What a body has
	for (const float Damping : { 0.0f, 0.5f, 5.0f, 100.0f })
	{
		Scene(FString::Printf(TEXT("damped/by_%s"), *FString::SanitizeFloat(Damping, 0).Replace(TEXT("."), TEXT("_"))), 1.5, FString::Printf(TEXT("A thrown and spun box with a damping of %g each."), Damping), [Damping]
		{
			Watch(TEXT("box"), Put<APushed>(V(0, 0, 0), [Damping](APushed& One) { One.Speed = V(500, 0, 500); One.Spin = V(0, 0, 200); One.Body->LinearDamping = One.Body->AngularDamping = Damping; }), TEXT("place turn Goes Turns"));
			InTheAir();
		});
	}
	Scene(TEXT("weighs/by_its_shape"), 0.5, TEXT("What bodies with no mass of their own weigh, by their shape, their scale and their material's density."), []
	{
		const auto Of = [](const TCHAR* Name, double X, const FVector& Size, float Density)
		{
			Watch(Name, Put<APushed>(V(X, 0, 0), [&](APushed& One) { One.Body->Mass = 0; One.SetActorScale3D(Size); One.Shape->SetPhysMaterialOverride(Material(0.5f, 0, -1, -1, Density, 1)); }), TEXT("Weighs"));
		};
		Of(TEXT("plain"), 0, V(1, 1, 1), 1);
		Of(TEXT("large"), 300, V(2, 2, 2), 1);
		Of(TEXT("uneven"), 700, V(1, 0.5, 2), 1);
		Of(TEXT("steel"), 1000, V(1, 1, 1), 7.8f);
		Of(TEXT("cork"), 1300, V(1, 1, 1), 0.2f);
		From(3);
	});
	Scene(TEXT("weighs/by_default"), 0.5, TEXT("What a box of 1 m weighs whose material is everything's: Unreal raises it to a power of 0.75."), []
	{
		Watch(TEXT("box"), Put<APushed>(V(0, 0, 0), [&](APushed& One) { One.Body->Mass = 0; }), TEXT("Weighs"));
		From(3);
	});
	Scene(TEXT("weighs/when_hit"), 1.5, TEXT("A heavy box runs into a light one."), []
	{
		Floor(Material(0, 0), 6000);
		const auto Smooth = [](APushed& One) { One.Shape->SetPhysMaterialOverride(Material(0, 0)); };
		Watch(TEXT("heavy"), Put<APushed>(V(-400, 0, 50.5), [&](APushed& One) { Smooth(One); One.Body->Mass = 50; One.Speed = V(400, 0, 0); }), TEXT("place"));
		Watch(TEXT("light"), Put<APushed>(V(0, 0, 50.5), [&](APushed& One) { Smooth(One); One.Body->Mass = 5; }), TEXT("place"));
		Soft();
	});
	const TPair<const TCHAR*, bool UPurrBodyComponent::*> Locks[] =
	{
		{ TEXT("x"), &UPurrBodyComponent::bLockXTranslation }, { TEXT("y"), &UPurrBodyComponent::bLockYTranslation }, { TEXT("z"), &UPurrBodyComponent::bLockZTranslation },
		{ TEXT("roll"), &UPurrBodyComponent::bLockXRotation }, { TEXT("pitch"), &UPurrBodyComponent::bLockYRotation }, { TEXT("yaw"), &UPurrBodyComponent::bLockZRotation },
	};
	for (const auto& [Name, Lock] : Locks)
	{
		Scene(FString(TEXT("locked/")) + Name, 1, FString::Printf(TEXT("A box whose %s is locked is thrown and spun on all axes."), Name), [Lock]
		{
			Watch(TEXT("box"), Put<APushed>(V(0, 0, 0), [Lock](APushed& One) { One.Speed = V(300, 200, 400); One.Spin = V(90, 60, 120); (*One.Body).*Lock = true; }), TEXT("place turn"));
			InTheAir();
			Allow(TEXT("turn"), 2);
		});
	}
	const TPair<const TCHAR*, EPurrPlane> Planes[] = { { TEXT("yz"), EPurrPlane::YZPlane }, { TEXT("xz"), EPurrPlane::XZPlane }, { TEXT("xy"), EPurrPlane::XYPlane } };
	for (const auto& [Name, Is] : Planes)
	{
		Scene(FString::Printf(TEXT("locked/plane_%s"), Name), 1, FString::Printf(TEXT("A box held to the %s plane is thrown and spun on all axes."), Name), [Is]
		{
			Watch(TEXT("box"), Put<APushed>(V(0, 0, 0), [Is](APushed& One) { One.Speed = V(300, 200, 400); One.Spin = V(90, 60, 120); One.Body->Plane = Is; }), TEXT("place turn"));
			InTheAir();
		});
	}
	Scene(TEXT("locked/falls_over"), 2, TEXT("A box that can't turn lands on its edge and stays so."), []
	{
		Floor();
		Watch(TEXT("box"), Put<ACrate>(V(0, 0, 250), [](ACrate& One) { One.SetActorRotation(FRotator(30, 0, 0)); One.Body->bLockXRotation = One.Body->bLockYRotation = One.Body->bLockZRotation = true; }), TEXT("place turn"));
		Soft();
	});
	Scene(TEXT("center/tips_over"), 2, TEXT("A box whose center of mass is out over its edge tips over."), []
	{
		Block(TEXT("Cube"), V(0, 0, -50), V(100, 400, 100));
		Floor();
		Watch(TEXT("box"), Put<ACrate>(V(0, 0, 51), [](ACrate& One) { One.Body->CenterOfMassOffset = V(70, 0, 0); }), TEXT("place turn"));
		Soft();
	});
	Scene(TEXT("center/spins"), 1, TEXT("A box in the air spins round its center of mass, which isn't its middle."), []
	{
		Watch(TEXT("box"), Put<APushed>(V(0, 0, 0), [](APushed& One) { One.Body->CenterOfMassOffset = V(40, 0, 0); One.Spin = V(0, 0, 180); }), TEXT("place turn Goes"));
		InTheAir();
	});

	// What is done to a body
	Pushed(TEXT("not"), EPush::None, TEXT("A box is thrown up and spun, and left alone."), [](APushed& One) { One.Speed = V(200, 0, 600); One.Spin = V(0, 0, 180); });
	Pushed(TEXT("tumbles"), EPush::None, TEXT("A long box spins about all its axes."), [](APushed& One) { One.Shape->SetBoxExtent(V(100, 40, 20)); One.Spin = V(200, 100, 50); });
	Pushed(TEXT("force"), EPush::Force, TEXT("A force for ten ticks."));
	Pushed(TEXT("two_forces"), EPush::Twice, TEXT("Two forces a tick for ten ticks."));
	Pushed(TEXT("acceleration"), EPush::Accelerate, TEXT("An acceleration for ten ticks."));
	Pushed(TEXT("impulse"), EPush::Impulse, TEXT("An impulse."));
	Pushed(TEXT("kick"), EPush::Kick, TEXT("An impulse that is a change of velocity."));
	Pushed(TEXT("torque_radians"), EPush::TorqueRadians, TEXT("A torque in radians for ten ticks."));
	Pushed(TEXT("torque_degrees"), EPush::TorqueDegrees, TEXT("A torque in degrees for ten ticks."));
	Pushed(TEXT("spin_up"), EPush::SpinUp, TEXT("An angular acceleration for ten ticks."));
	Pushed(TEXT("angular_impulse_radians"), EPush::AngularImpulseRadians, TEXT("An angular impulse in radians."));
	Pushed(TEXT("angular_impulse_degrees"), EPush::AngularImpulseDegrees, TEXT("An angular impulse in degrees."));
	Pushed(TEXT("angular_kick"), EPush::AngularKick, TEXT("An angular impulse that is a change of velocity."));
	Pushed(TEXT("force_at"), EPush::ForceAt, TEXT("A force off its middle for ten ticks."));
	Pushed(TEXT("impulse_at"), EPush::ImpulseAt, TEXT("An impulse off its middle."));
	Pushed(TEXT("impulse_at_a_long_one"), EPush::ImpulseAt, TEXT("An impulse off the middle of a turned long box."), [](APushed& One) { One.Shape->SetBoxExtent(V(100, 40, 20)); One.SetActorRotation(FRotator(20, 30, 40)); });
	Pushed(TEXT("speed"), EPush::Speed, TEXT("Its velocity is set."), [](APushed& One) { One.Speed = V(-100, 0, 0); });
	Pushed(TEXT("speed_more"), EPush::SpeedMore, TEXT("Its velocity is added to."), [](APushed& One) { One.Speed = V(-100, 0, 0); });
	Pushed(TEXT("spin"), EPush::Spin, TEXT("Its angular velocity is set."), [](APushed& One) { One.Spin = V(0, 0, 90); });
	Pushed(TEXT("spin_more"), EPush::SpinMore, TEXT("Its angular velocity is added to."), [](APushed& One) { One.Spin = V(0, 0, 90); });
	Pushed(TEXT("spin_radians"), EPush::SpinRadians, TEXT("Its angular velocity is set in radians."));
	Pushed(TEXT("fast_spin"), EPush::None, TEXT("It spins faster than Unreal lets a body, which is 3600 degrees a second."), [](APushed& One) { One.Spin = V(0, 0, 7000); });
	Pushed(TEXT("speed_then_force"), EPush::SpeedThenForce, TEXT("Its velocity is set and then a force added, in one tick."));
	Pushed(TEXT("force_then_speed"), EPush::ForceThenSpeed, TEXT("A force is added and then its velocity set, in one tick."));
	Pushed(TEXT("teleport"), EPush::Teleport, TEXT("It is put elsewhere as it flies."), [](APushed& One) { One.Speed = V(200, 0, 300); });
	Pushed(TEXT("turn"), EPush::Turn, TEXT("It is turned as it flies and spins."), [](APushed& One) { One.Speed = V(200, 0, 300); One.Spin = V(0, 0, 90); });
	Pushed(TEXT("teleport_to"), EPush::TeleportTo, TEXT("It is put elsewhere by TeleportTo as it flies."), [](APushed& One) { One.Speed = V(200, 0, 300); });
	Pushed(TEXT("gravity_off"), EPush::GravityOff, TEXT("Its gravity is turned off as it falls."));
	Pushed(TEXT("gravity_off_and_on"), EPush::GravityBlink, TEXT("Its gravity is turned off as it falls, and on again."));
	Pushed(TEXT("freeze"), EPush::Freeze, TEXT("It stops simulating as it flies."), [](APushed& One) { One.Speed = V(300, 0, 300); One.Spin = V(0, 0, 90); });
	Pushed(TEXT("freeze_and_go"), EPush::FreezeAndGo, TEXT("It stops simulating as it flies, and goes on later."), [](APushed& One) { One.Speed = V(300, 0, 300); One.Spin = V(0, 0, 90); });
	Pushed(TEXT("sleep"), EPush::Sleep, TEXT("It is put to sleep as it falls."));
	Pushed(TEXT("heavier"), EPush::Heavier, TEXT("Its mass is set to four times as much, and then it's pushed."));
	Pushed(TEXT("damp"), EPush::Damp, TEXT("Its dampings are set as it flies."), [](APushed& One) { One.Speed = V(300, 0, 300); One.Spin = V(0, 0, 90); });
	Pushed(TEXT("center"), EPush::Center, TEXT("Its center of mass is moved, and then it's pushed."));
	const TCHAR* const Lopsided[][2] = { { TEXT("as_made"), TEXT("nothing else") }, { TEXT("shape_off"), TEXT("one is off for a while") }, { TEXT("shape_moved"), TEXT("one is elsewhere for a while") },
		{ TEXT("larger"), TEXT("one is larger for a while") } };
	for (int32 i = 0; i < 4; i++)
	{
		Scene(FString(TEXT("lopsided/")) + Lopsided[i][0], 1.2, FString::Printf(TEXT("A body of two boxes, whose weight isn't about its middle, goes and turns: %s."), Lopsided[i][1]), [i]
		{
			ALopsided* One = Put<ALopsided>(V(0, 0, 200), [&](ALopsided& Is) { Is.How = ELopsided(i); Is.Body->Mass = 0; });
			for (UPrimitiveComponent* Box : { One->Shape.Get(), One->Part.Get() }) Box->SetPhysMaterialOverride(Material(0.5f, 0, -1, -1, 1, 1));
			Watch(TEXT("body"), One, TEXT("place turn Goes Turns Middle"));
			Allow(TEXT("place"), 5, 2);
		});
	}
	Scene(TEXT("tops/given"), 0.7, TEXT("It is given 7000 degrees a second. The project's Max Angular Velocity is Unreal's own, 3600."), []
	{
		Watch(TEXT("top"), Put<ATop>(V(0, 0, 0), [](ATop& One) { One.Spin = V(0, 0, 7000); }), TEXT("Turns May"));
	});
	Scene(TEXT("tops/set"), 0.7, TEXT("Its code gives it a Max Angular Velocity of 85 radians a second as it plays, which is 4870 degrees."), []
	{
		Watch(TEXT("top"), Put<ATop>(V(0, 0, 0), [](ATop& One) { One.Spin = V(0, 0, 7000); One.bAlways = true; One.Sets = ETop::Radians; One.To = 85; }), TEXT("Turns May"));
	});
	Scene(TEXT("pushed/another"), 0.7, TEXT("One Actor pushes another's body."), []
	{
		ACrate* Other = Put<ACrate>(V(300, 0, 0));
		Put<AShover>(V(0, 0, 0), [Other](AShover& One) { One.On = Other; });
		Watch(TEXT("other"), Other, TEXT("place turn"));
		InTheAir();
	});
	for (int32 i = 0; i < 8; i++)
	{
		const FString Name = FString::Printf(TEXT("blast/%s%s%s"), i & 1 ? TEXT("force") : TEXT("impulse"), i & 2 ? TEXT("_linear") : TEXT("_constant"), i & 4 ? TEXT("_change") : TEXT(""));
		Scene(Name, 0.8, TEXT("Three boxes near, far and out of reach of a radial push."), [i]
		{
			ACrate* Near = Put<ACrate>(V(100, 50, 0));
			ACrate* Far = Put<ACrate>(V(-300, 0, 200));
			ACrate* Out = Put<ACrate>(V(0, 800, 0));
			Put<ABlast>(V(0, 0, 0), [=](ABlast& One) { One.All = { Near, Far, Out }; One.bForce = i & 1; One.bLinear = i & 2; One.bChange = i & 4; });
			Watch(TEXT("near"), Near, TEXT("place turn"));
			Watch(TEXT("far"), Far, TEXT("place turn"));
			Watch(TEXT("out"), Out, TEXT("place turn"));
			InTheAir();
		});
	}
	Scene(TEXT("sleeps/at_rest"), 4, TEXT("A box that lies still falls asleep, and one that runs into it wakes it."), []
	{
		Floor(Material(0.2f, 0), 6000);
		const auto Smooth = [](APushed& One) { One.Shape->SetPhysMaterialOverride(Material(0.2f, 0)); };
		Watch(TEXT("rests"), Put<APushed>(V(0, 0, 50), Smooth), TEXT("place"));
		Watch(TEXT("comes"), Put<APushed>(V(-1500, 0, 50), [&](APushed& One) { Smooth(One); One.Speed = V(900, 0, 0); }), TEXT("place"));
		Soft();
	});
	for (const bool bCCD : { false, true })
	{
		Scene(bCCD ? TEXT("fast/at_a_wall_with_ccd") : TEXT("fast/at_a_wall"), 0.5, FString::Printf(TEXT("A small ball at 200 m/s at a thin wall, %s Use CCD."), bCCD ? TEXT("with") : TEXT("without")), [bCCD]
		{
			Block(TEXT("Cube"), V(0, 0, 0), V(5, 300, 300), FRotator::ZeroRotator, Material(0, 0));
			Watch(TEXT("ball"), Put<AThrownBall>(V(-900, 0, 0), [bCCD](AThrownBall& One) { One.Shape->SetSphereRadius(10); One.Shape->SetPhysMaterialOverride(Material(0, 0)); One.Speed = V(20000, 0, 0); One.Body->bUseCCD = bCCD; }), TEXT("place"));
			Soft();
		});
	}

	// Bodies that code moves
	const TPair<const TCHAR*, EGo> Goes[] =
	{
		{ TEXT("set_location"), EGo::SetLocation }, { TEXT("offset"), EGo::Offset }, { TEXT("set_both"), EGo::SetBoth }, { TEXT("teleport"), EGo::Teleport },
	};
	for (const auto& [Name, By] : Goes)
	{
		Scene(FString(TEXT("moved/pushes_by_")) + Name, 1.5, FString::Printf(TEXT("A slab that code moves (%s) runs into a box in the air of a floor."), Name), [By]
		{
			Floor(nullptr, 6000);
			ACrate* Box = Put<ACrate>(V(0, 0, 50.5));
			Watch(TEXT("slab"), Put<ASlab>(V(-400, 0, 60), [By](ASlab& One) { One.By = By; One.Speed = V(300, 0, 0); }), TEXT("place turn"));
			Watch(TEXT("box"), Box, TEXT("place turn"));
			Soft();
		});
		Scene(FString(TEXT("moved/stops_at_a_wall_by_")) + Name, 1, FString::Printf(TEXT("A slab that code moves (%s) comes to a wall."), Name), [By]
		{
			Block(TEXT("Cube"), V(300, 0, 0), V(100, 400, 400));
			Watch(TEXT("slab"), Put<ASlab>(V(-200, 0, 0), [By](ASlab& One) { One.By = By; One.Speed = V(500, 0, 0); }), TEXT("place turn"));
		});
	}
	Scene(TEXT("moved/carries"), 2, TEXT("A box rides a slab that goes to and fro."), []
	{
		Watch(TEXT("slab"), Put<ASlab>(V(0, 0, 0), [](ASlab& One) { One.Speed = V(200, 0, 0); One.bBack = true; One.Shape->SetPhysMaterialOverride(Material(0.7f, 0)); }), TEXT("place"));
		Watch(TEXT("box"), Put<ACrate>(V(0, 0, 71), [](ACrate& One) { One.Shape->SetPhysMaterialOverride(Material(0.7f, 0)); }), TEXT("place turn"));
		Soft();
	});
	Scene(TEXT("moved/lifts"), 2, TEXT("A box rides a slab that goes up and down."), []
	{
		Watch(TEXT("slab"), Put<ASlab>(V(0, 0, 0), [](ASlab& One) { One.Speed = V(0, 0, 200); One.bBack = true; }), TEXT("place"));
		Watch(TEXT("box"), Put<ACrate>(V(0, 0, 71)), TEXT("place turn"));
		Soft();
	});
	Scene(TEXT("moved/turns"), 1.5, TEXT("A turning slab sweeps a box round."), []
	{
		Floor(nullptr, 6000);
		Watch(TEXT("slab"), Put<ASlab>(V(0, 0, 60), [](ASlab& One) { One.By = EGo::Turn; One.Spin = FRotator(0, 90, 0); }), TEXT("place turn"));
		Watch(TEXT("box"), Put<ACrate>(V(210, 0, 50.5)), TEXT("place turn"));
		Soft();
	});
	Scene(TEXT("moved/carousel"), 2, TEXT("A box rides a slab that turns under it."), []
	{
		Watch(TEXT("slab"), Put<ASlab>(V(0, 0, 0), [](ASlab& One) { One.By = EGo::Turn; One.Spin = FRotator(0, 60, 0); One.Shape->SetPhysMaterialOverride(Material(0.7f, 0)); }), TEXT("turn"));
		Watch(TEXT("box"), Put<ACrate>(V(80, 0, 71), [](ACrate& One) { One.Shape->SetPhysMaterialOverride(Material(0.7f, 0)); }), TEXT("place turn"));
		Soft();
	});
}
