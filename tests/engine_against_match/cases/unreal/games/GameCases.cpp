// Pieces of games: turrets and shells, guards and coins, doors, lifts, barrels, what is carried and thrown

#include "PhysicsEngine/PhysicsConstraintActor.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Scene.h"
#include "Toys.h"

using namespace Against;

namespace
{
	void Near()
	{
		Allow(TEXT("place"), 5, 2);
		Allow(TEXT("turn"), 3, 2);
		Allow(TEXT("count"), 1, 2);
		Allow(TEXT("flag"), 1, 2);
		Allow(TEXT("number"), 2, 2);
	}
}

CASES(games)
{
	Scene(TEXT("turret/shoots"), 3.5, TEXT("A turret turns to a target, shoots it down, and again as it comes back elsewhere."), []
	{
		ATargetDummy* Target = Put<ATargetDummy>(V(800, 600, 0), [](ATargetDummy& Is) { Is.ComesBackAt = Middle() + V(-600, 700, 0); });
		ATurret* One = Put<ATurret>(V(0, 0, 0), [&](ATurret& Is) { Is.Target = Target; });
		Watch(TEXT("turret"), One, TEXT("turn Shots Off"));
		Watch(TEXT("target"), Target, TEXT("place Health Hits Deaths bAway"));
		WatchMade(TEXT("shell"), AShell::StaticClass(), TEXT("place turn"));
		Near();
		Allow(TEXT("place"), 110, 2); // 50 cm a tick
	});
	Scene(TEXT("shell/drops"), 1.5, TEXT("A shell flies in an arc and ends on the floor."), []
	{
		Floor(nullptr, 6000);
		AShell* One = Put<AShell>(V(-1000, 0, 100), [](AShell& Is) { Is.Velocity = V(1500, 0, 400); Is.Drop = 980; });
		Watch(TEXT("shell"), One, TEXT("place turn there"));
		Near();
	});
	Scene(TEXT("guard/patrols"), 5, TEXT("A guard goes round four posts, rests at each, and has the coins on its way."), []
	{
		AGuard* One = Put<AGuard>(V(0, 0, 0), [](AGuard& Is) { Is.Posts = { Middle() + V(300, 0, 0), Middle() + V(300, 300, 0), Middle() + V(0, 300, 100), Middle() }; });
		for (int32 i = 0; i < 4; i++) Put<ACoin>(V(200, 80 * i, 0), [i](ACoin& Is) { Is.Worth = 1 + i; });
		Watch(TEXT("guard"), One, TEXT("place turn Next Resting Purse Rounds"));
		WatchCount(TEXT("coins"), ACoin::StaticClass());
		Near();
		Allow(TEXT("count"), 1, 3);
	});
	Scene(TEXT("door/opens_by_a_curve"), 4, TEXT("A door opens by a curve as a guard comes, and shuts behind it."), []
	{
		static UCurveFloat* Curve = nullptr;
		if (!Curve)
		{
			Curve = NewObject<UCurveFloat>(CreatePackage(TEXT("/Temp/Against/Opens")), TEXT("Opens"), RF_Public | RF_Standalone);
			Curve->AddToRoot();
			Curve->FloatCurve.SetKeyInterpMode(Curve->FloatCurve.AddKey(0, 0), RCIM_Cubic);
			Curve->FloatCurve.SetKeyInterpMode(Curve->FloatCurve.AddKey(0.4f, 150), RCIM_Cubic);
			Curve->FloatCurve.SetKeyInterpMode(Curve->FloatCurve.AddKey(1, 200), RCIM_Linear);
			Curve->FloatCurve.AutoSetTangents();
		}
		ASlidingDoor* Door = Put<ASlidingDoor>(V(0, 0, 0), [](ASlidingDoor& Is) { Is.Opens = Curve; });
		Put<AGuard>(V(-600, 0, 0), [](AGuard& Is) { Is.Posts = { Middle() + V(600, 0, 0), Middle() + V(600, 0, 10) }; });
		Watch(TEXT("door"), Door, TEXT("Near Time"));
		Watch(TEXT("leaf"), Door->Leaf, TEXT("place"));
		Near();
		Allow(TEXT("number"), 0.05, 1);
	});
	Scene(TEXT("lift/carries"), 4.5, TEXT("A lift that a timer sends goes up and down with a crate on it."), []
	{
		Watch(TEXT("lift"), Put<ALift>(V(0, 0, 0)), TEXT("place Goes Way"));
		Watch(TEXT("crate"), Put<ACrate>(V(30, 0, 60)), TEXT("place turn"));
		Near();
		Allow(TEXT("place"), 25, 2); // It lands on a corner
		Allow(TEXT("turn"), 8, 2);
		Allow(TEXT("number"), 0.05, 2);
	});
	Scene(TEXT("barrels/chain"), 2, TEXT("A barrel blows up, and sets off those near it, one after the other."), []
	{
		Floor(nullptr, 6000);
		for (int32 i = 0; i < 4; i++) Watch(FString::Printf(TEXT("barrel%d"), i), Put<ABarrel>(V(-300 + 200 * i, 0, 50), [i](ABarrel& Is) { Is.Fuse = i ? -1 : 20; }), TEXT("place there"));
		Near();
		Allow(TEXT("place"), 10, 2);
	});
	Scene(TEXT("belt/carries"), 3, TEXT("A crate falls on a belt, is carried along it and falls off its end."), []
	{
		Block(TEXT("Cube"), V(0, 0, -50), V(800, 200, 100));
		Put<ABelt>(V(0, 0, 30));
		Watch(TEXT("crate"), Put<ACrate>(V(-300, 0, 120)), TEXT("place"));
		Near();
	});
	Scene(TEXT("follows/a_guard"), 3, TEXT("One keeps behind a guard and looks at it, by VInterpTo and a slerp."), []
	{
		AGuard* One = Put<AGuard>(V(0, 0, 0), [](AGuard& Is) { Is.Posts = { Middle() + V(300, 0, 0), Middle() + V(300, 400, 0) }; });
		Watch(TEXT("camera"), Put<AFollower>(V(-300, 0, 150), [&](AFollower& Is) { Is.After = One; }), TEXT("place turn"));
		Near();
	});

	// What is held and let go
	for (const auto& [Name, Does, Says] : std::initializer_list<std::tuple<const TCHAR*, ECarries, const TCHAR*>>{
		{ TEXT("carries/lets_go"), ECarries::LetsGo, TEXT("A crate is taken along and let go.") },
		{ TEXT("carries/throws"), ECarries::Throws, TEXT("A crate is taken along, let go and pushed in the same tick.") },
		{ TEXT("carries/throws_by_speed"), ECarries::ThrowsSpeed, TEXT("A crate is taken along, let go and given a speed in the same tick.") },
		{ TEXT("carries/throws_late"), ECarries::LetsGoLate, TEXT("A crate is taken along, let go, and pushed two ticks later.") },
		{ TEXT("carries/swings"), ECarries::Swings, TEXT("A crate is swung round, let go and pushed.") } })
	{
		Scene(Name, 1.5, Says, [Does]
		{
			ACrate* Has = Put<ACrate>(V(150, 0, 0));
			Watch(TEXT("crate"), Has, TEXT("place turn"));
			Put<ACarrierBot>(V(0, 0, 0), [&](ACarrierBot& Is) { Is.Has = Has; Is.Does = Does; });
			Near();
		});
	}
	for (const bool bRope : { true, false })
	{
		Scene(bRope ? TEXT("wrecks/the_rope") : TEXT("wrecks/the_other_end"), 1.5, bRope ? TEXT("The Physics Constraint Actor that a crate hangs on is destroyed.") : TEXT("The crate that another hangs on is destroyed."), [bRope]
		{
			ACrate* Holds = Put<ACrate>(V(0, 0, 0), [](ACrate& Is) { Is.Body->Type = EPurrBodyType::Kinematic; });
			ACrate* Hangs = Put<ACrate>(V(200, 0, 0));
			APhysicsConstraintActor* Rope = Put<APhysicsConstraintActor>(V(0, 0, 0), [&](APhysicsConstraintActor& Is)
			{
				Is.GetConstraintComp()->SetConstrainedComponents(Holds->Shape, NAME_None, Hangs->Shape, NAME_None);
			});
			Put<AWrecker>(V(0, 300, 0), [&](AWrecker& Is) { Is.Takes = bRope ? static_cast<AActor*>(Rope) : Holds; });
			Watch(TEXT("crate"), Hangs, TEXT("place turn"));
			Near();
			Allow(TEXT("place"), 25, 2); // It's let go as it swings
		});
	}
}
