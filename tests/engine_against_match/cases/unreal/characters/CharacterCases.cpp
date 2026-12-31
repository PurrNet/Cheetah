// Character Movement: walking, slopes, steps, jumps, falls, what carries it and what it pushes

#include "Engine/StaticMeshActor.h"
#include "Scene.h"
#include "Walkers.h"

using namespace Against;

namespace
{
	const TCHAR* const Its = TEXT("place turn Goes bGrounded Landings");
	const FVector Ahead(1, 0, 0);

	// One that has stood a while on what's under it
	AWalker* Walks(const FVector& At, TFunction<void(AWalker&)> Set, const FVector& Way = Ahead, EDoes Does = EDoes::None)
	{
		Allow(TEXT("place"), 4, 2);
		Allow(TEXT("number"), 20, 2);
		Allow(TEXT("flag"), 1, 2);
		Allow(TEXT("count"), 1, 2);
		From(6);
		AWalker* One = Put<AWalker>(At + V(0, 0, 90.15), [&](AWalker& Is) { Is.Way = Way; Is.Does = Does; Is.WalksFrom = 5; if (Set) Set(Is); });
		Watch(TEXT("walker"), One, Its);
		return One;
	}
	void OnAFloor(const FString& Name, double Seconds, const FString& Says, EDoes Does, TFunction<void(AWalker&)> Set = {}, const FVector& Way = Ahead)
	{
		Scene(Name, Seconds, Says, [=]
		{
			Floor(nullptr, 6000);
			Walks(V(0, 0, 0), Set, Way, Does);
		});
	}
	void Along(const FString& Name, double Seconds, const FString& Says, TFunction<void()> Make, const FVector& At = V(-300, 0, 0), TFunction<void(AWalker&)> Set = {}, const FVector& Way = Ahead)
	{
		Scene(Name, Seconds, Says, [=]
		{
			Make();
			Walks(At, Set, Way);
		});
	}
	void Slope(double Degrees, double From = 0, double Wide = 500) // Up along X from there
	{
		const FRotator Turn(Degrees, 0, 0);
		Block(TEXT("Cube"), V(From, 0, 0) + Turn.RotateVector(V(600, 0, -50)), V(1200, Wide, 100), Turn);
	}
	FVector OnASlope(double Degrees, double X, double From) // Where one stands that's round below
	{
		const double Turn = FMath::DegreesToRadians(Degrees);
		return V(X, 0, (X - From) * FMath::Tan(Turn) + 34 / FMath::Cos(Turn) - 34);
	}
	void Loose(double Place, double Number, int32 Ticks = 2)
	{
		Allow(TEXT("place"), Place, Ticks);
		Allow(TEXT("number"), Number, Ticks);
	}
}

CASES(characters)
{
	Scene(TEXT("stands/as_it_begins"), 0.3, TEXT("It is put just above a floor as the match begins."), []
	{
		Floor();
		Loose(1.5, 1, 3);
		Allow(TEXT("flag"), 1, 3);
		Allow(TEXT("count"), 1, 3);
		Watch(TEXT("walker"), Put<AWalker>(V(0, 0, 90.15)), TEXT("place bGrounded AllLandings"));
	});
	// On a floor
	OnAFloor(TEXT("walks/ahead"), 2, TEXT("It walks ahead."), EDoes::None);
	OnAFloor(TEXT("walks/aslant"), 1, TEXT("It walks aslant, with an input longer than 1."), EDoes::None, {}, V(1, 1, 0));
	OnAFloor(TEXT("walks/slowly"), 1, TEXT("It walks with an input of 0.3."), EDoes::None, {}, V(0.3, 0, 0));
	OnAFloor(TEXT("walks/stops"), 1.5, TEXT("It walks and lets go."), EDoes::Stops);
	OnAFloor(TEXT("walks/stops_dead"), 1, TEXT("It walks and is stopped at once."), EDoes::StopsDead);
	OnAFloor(TEXT("walks/turns_back"), 1.5, TEXT("It walks and turns back."), EDoes::TurnsBack);
	OnAFloor(TEXT("walks/halfway"), 1.5, TEXT("It walks and then holds the stick halfway."), EDoes::Halfway);
	OnAFloor(TEXT("walks/circles"), 3, TEXT("It walks in a circle."), EDoes::Circles);
	OnAFloor(TEXT("walks/ice"), 2, TEXT("It walks on ice: little friction and braking."), EDoes::Stops, [](AWalker& Is) { Is.Movement->GroundFriction = 0.5f; Is.Movement->BrakingDecelerationWalking = 100; });
	OnAFloor(TEXT("walks/faster"), 1.5, TEXT("It has another speed and acceleration."), EDoes::Stops, [](AWalker& Is) { Is.Movement->MaxWalkSpeed = 1200; Is.Movement->MaxAcceleration = 800; });
	OnAFloor(TEXT("walks/turns_to_go"), 2, TEXT("It turns the way it walks."), EDoes::Circles, [](AWalker& Is) { Is.Movement->bOrientRotationToMovement = true; });
	OnAFloor(TEXT("walks/turns_round"), 2, TEXT("It turns round to walk back."), EDoes::TurnsBack, [](AWalker& Is) { Is.Movement->bOrientRotationToMovement = true; Is.Movement->RotationRate = 180; }, V(1, 0.2, 0));
	OnAFloor(TEXT("walks/teleports"), 1.5, TEXT("It is put elsewhere, a meter up."), EDoes::Teleports, [](AWalker&) { Loose(11, 20); });
	OnAFloor(TEXT("walks/is_turned"), 1, TEXT("One that is turned as it's made walks the same way."), EDoes::None, [](AWalker& Is) { Is.SetActorRotation(FRotator(0, 90, 0)); });
	OnAFloor(TEXT("walks/scaled"), 1.5, TEXT("One half as large again walks and jumps."), EDoes::Jumps, [](AWalker& Is) { Is.SetActorScale3D(V(1.5, 1.5, 1.5)); Is.SetActorLocation(Middle() + V(0, 0, 134.2)); });

	// In the air
	OnAFloor(TEXT("jumps/standing"), 1.5, TEXT("It jumps as it stands."), EDoes::Jumps, {}, V(0, 0, 0));
	OnAFloor(TEXT("jumps/walking"), 1.8, TEXT("It jumps as it walks."), EDoes::Jumps);
	OnAFloor(TEXT("jumps/higher"), 2, TEXT("It jumps higher, in less gravity."), EDoes::Jumps, [](AWalker& Is) { Is.Movement->JumpZVelocity = 700; Is.Movement->GravityScale = 1.5f; });
	OnAFloor(TEXT("jumps/twice"), 2, TEXT("It jumps once more in the air."), EDoes::JumpsTwice, [](AWalker& Is) { Is.Movement->JumpMaxCount = 2; });
	OnAFloor(TEXT("jumps/twice_with_one"), 2, TEXT("It has one jump, and jumps in the air."), EDoes::JumpsTwice);
	OnAFloor(TEXT("jumps/held"), 2, TEXT("Its jump is held for half a second."), EDoes::JumpsHeld, [](AWalker& Is) { Is.Movement->JumpMaxHoldTime = 0.3f; });
	OnAFloor(TEXT("jumps/held_for_nothing"), 2, TEXT("Its jump is held where that does nothing."), EDoes::JumpsHeld);
	OnAFloor(TEXT("jumps/at_every_landing"), 2, TEXT("Its jump is asked for in every tick, as by a key held down."), EDoes::Hops, {}, V(0, 0, 0));
	OnAFloor(TEXT("jumps/steers"), 1.5, TEXT("It steers in the air, as far as Air Control lets it."), EDoes::JumpsAndSteers, [](AWalker&) { Loose(6, 50); });
	OnAFloor(TEXT("jumps/steers_well"), 1.5, TEXT("It steers in the air with all of its control."), EDoes::JumpsAndSteers, [](AWalker& Is) { Is.Movement->AirControl = 1; Loose(6, 50); });
	OnAFloor(TEXT("jumps/slowed_in_the_air"), 1.5, TEXT("It is slowed in the air."), EDoes::Jumps, [](AWalker& Is) { Is.Movement->FallingLateralFriction = 2; Is.Movement->BrakingDecelerationFalling = 500; });
	OnAFloor(TEXT("launched/adds"), 1.5, TEXT("It is launched as it walks."), EDoes::Launched);
	OnAFloor(TEXT("launched/instead"), 1.5, TEXT("It is launched in place of its own speed."), EDoes::LaunchedOver);
	Along(TEXT("falls/onto_a_floor"), 2, TEXT("It falls 5 m onto a floor."), [] { Floor(); }, V(0, 0, 500), {}, V(0, 0, 0));
	Along(TEXT("falls/off_a_ledge"), 2, TEXT("It walks off a ledge of 3 m."), [] { Floor(nullptr, 6000); Block(TEXT("Cube"), V(-400, 0, 150), V(800, 400, 300)); }, V(-300, 0, 300));
	Along(TEXT("falls/head_first"), 1.5, TEXT("It jumps up against a ceiling."), [] { Floor(); Block(TEXT("Cube"), V(0, 0, 260), V(800, 400, 100)); }, V(0, 0, 0), [](AWalker& Is) { Is.Does = EDoes::Jumps; Loose(4, 20, 4); Allow(TEXT("count"), 1, 4); }, V(0, 0, 0));
	Along(TEXT("falls/onto_a_steep_slope"), 2, TEXT("It falls on a slope of 60 degrees, and slides off it."), [] { Floor(nullptr, 6000); Slope(60, -300); }, V(-100, 0, 700), {}, V(0, 0, 0));
	Along(TEXT("falls/against_a_wall"), 1.5, TEXT("It falls as it walks against a wall."), [] { Floor(); Block(TEXT("Cube"), V(100, 0, 400), V(100, 400, 800)); }, V(0, 0, 400), [](AWalker&) { Loose(5, 50); });

	// Slopes, steps and edges
	for (const int32 Degrees : { 10, 30, 44, 46, 60 })
	{
		Along(FString::Printf(TEXT("slopes/up_%d"), Degrees), 1.5, FString::Printf(TEXT("It walks up to a slope of %d degrees."), Degrees), [Degrees] { Floor(nullptr, 6000); Slope(Degrees); }, V(-200, 0, 0));
	}
	for (const int32 Degrees : { 10, 30, 44 })
	{
		Along(FString::Printf(TEXT("slopes/down_%d"), Degrees), 1.5, FString::Printf(TEXT("It walks down a slope of %d degrees."), Degrees), [Degrees] { Slope(-Degrees); Block(TEXT("Cube"), V(-500, 0, -50), V(1000, 500, 100)); }, V(-200, 0, 0));
		Along(FString::Printf(TEXT("slopes/across_%d"), Degrees), 1.5, FString::Printf(TEXT("It walks across a slope of %d degrees."), Degrees), [Degrees] { Slope(Degrees, -600, 2000); }, OnASlope(Degrees, -100, -600), {}, V(0, 1, 0));
	}
	Along(TEXT("slopes/stands"), 2, TEXT("It stands on a slope of 40 degrees, and stays."), [] { Slope(40, -600); }, OnASlope(40, 0, -600), {}, V(0, 0, 0));
	Along(TEXT("slopes/walkable_60"), 1.5, TEXT("It may walk up 65 degrees, and a slope has 60."), [] { Floor(nullptr, 6000); Slope(60); }, V(-200, 0, 0), [](AWalker& Is) { Is.Movement->WalkableFloorAngle = 65; });
	for (const int32 Degrees : { 50, 70 })
	{
		Along(FString::Printf(TEXT("slopes/jumps_up_%d"), Degrees), 2.5, FString::Printf(TEXT("It walks at a slope of %d degrees and its player hits the jump ten times a second."), Degrees), [Degrees] { Floor(nullptr, 6000); Slope(Degrees); }, V(-200, 0, 0), [](AWalker& Is) { Is.Does = EDoes::Mashes; });
	}
	for (const int32 High : { 20, 44, 48, 80 })
	{
		Along(FString::Printf(TEXT("steps/up_%d"), High), 1.2, FString::Printf(TEXT("It walks up a step of %d cm."), High), [High] { Floor(nullptr, 6000); Block(TEXT("Cube"), V(300, 0, High / 2.0), V(600, 400, High)); });
		Along(FString::Printf(TEXT("steps/down_%d"), High), 1.2, FString::Printf(TEXT("It walks down a step of %d cm."), High), [High] { Floor(nullptr, 6000); Block(TEXT("Cube"), V(-300, 0, High / 2.0), V(600, 400, High)); }, V(-200, 0, High));
	}
	Along(TEXT("steps/stairs"), 2.5, TEXT("It walks up stairs and off their end."), [] { Floor(nullptr, 6000); for (int32 i = 0; i < 8; i++) Block(TEXT("Cube"), V(50 + 40 * i, 0, 10 + 10 * i), V(40, 400, 20 + 20 * i)); });
	Along(TEXT("steps/stairs_down"), 2.5, TEXT("It walks down stairs."), [] { Floor(nullptr, 6000); for (int32 i = 0; i < 8; i++) Block(TEXT("Cube"), V(-50 - 40 * i, 0, 10 + 10 * i), V(40, 400, 20 + 20 * i)); Block(TEXT("Cube"), V(-500, 0, 80), V(260, 400, 160)); }, V(-450, 0, 160));
	Along(TEXT("steps/thin"), 1.5, TEXT("It walks over thin bars of 20 cm."), [] { Floor(nullptr, 6000); for (int32 i = 0; i < 3; i++) Block(TEXT("Cube"), V(150 * i, 0, 10), V(10, 400, 20)); });
	Along(TEXT("edges/stands_half_off"), 2, TEXT("It stands with its middle just past an edge."), [] { Block(TEXT("Cube"), V(-200, 0, -50), V(400, 400, 100)); }, V(15, 0, 0), {}, V(0, 0, 0));
	Along(TEXT("edges/stands_on_the_rim"), 2, TEXT("It stands with its middle 30 cm past an edge."), [] { Block(TEXT("Cube"), V(-200, 0, -50), V(400, 400, 100)); }, V(30, 0, 0), {}, V(0, 0, 0));
	Along(TEXT("edges/cliff"), 1.5, TEXT("It walks off a cliff slowly."), [] { Block(TEXT("Cube"), V(-200, 0, -50), V(400, 400, 100)); }, V(-60, 0, 0), {}, V(0.2, 0, 0));
	Along(TEXT("edges/gap"), 1.5, TEXT("It walks over a gap of 40 cm."), [] { Block(TEXT("Cube"), V(-300, 0, -50), V(600, 400, 100)); Block(TEXT("Cube"), V(340, 0, -50), V(600, 400, 100)); });

	// Walls and doorways
	Along(TEXT("walls/straight"), 1.2, TEXT("It walks straight at a wall."), [] { Floor(nullptr, 6000); Block(TEXT("Cube"), V(100, 0, 200), V(100, 800, 400)); });
	Along(TEXT("walls/aslant"), 1.5, TEXT("It walks at a wall aslant and slides along it."), [] { Floor(nullptr, 6000); Block(TEXT("Cube"), V(100, 0, 200), V(100, 3000, 400)); }, V(-200, 0, 0), {}, V(1, 0.6, 0));
	Along(TEXT("walls/corner"), 1.5, TEXT("It walks into a corner of two walls."), [] { Floor(nullptr, 6000); Block(TEXT("Cube"), V(100, 0, 200), V(100, 800, 400)); Block(TEXT("Cube"), V(0, 200, 200), V(400, 100, 400)); }, V(-200, 0, 0), {}, V(1, 1, 0));
	Along(TEXT("walls/leans"), 1.5, TEXT("It walks at a wall that leans over it."), [] { Floor(nullptr, 6000); Block(TEXT("Cube"), V(150, 0, 200), V(100, 800, 600), FRotator(20, 0, 0)); });
	for (const int32 Wide : { 80, 72, 69, 60 })
	{
		Along(FString::Printf(TEXT("doorways/%d_wide"), Wide), 1.5, FString::Printf(TEXT("One 68 cm wide walks through a doorway of %d cm."), Wide), [Wide]
		{
			Floor(nullptr, 6000);
			for (const double Side : { -1, 1 }) Block(TEXT("Cube"), V(0, Side * (Wide / 2.0 + 200), 150), V(60, 400, 300));
			Block(TEXT("Cube"), V(0, 0, 300), V(60, 800, 100));
		});
		Along(FString::Printf(TEXT("doorways/%d_wide_aslant"), Wide), 2, FString::Printf(TEXT("It comes to a doorway of %d cm a little beside it, and aslant."), Wide), [Wide]
		{
			Floor(nullptr, 6000);
			for (const double Side : { -1, 1 }) Block(TEXT("Cube"), V(0, Side * (Wide / 2.0 + 200), 150), V(60, 400, 300));
		}, V(-200, -40, 0), [](AWalker&) { Loose(4, 130); }, V(1, 0.2, 0));
	}
	for (const int32 High : { 200, 180, 177, 170 })
	{
		Along(FString::Printf(TEXT("doorways/%d_high"), High), 1.5, FString::Printf(TEXT("One 176 cm tall walks under a beam at %d cm."), High), [High] { Floor(nullptr, 6000); Block(TEXT("Cube"), V(100, 0, High + 100), V(200, 800, 200)); });
	}

	// Round things
	Along(TEXT("round/rock"), 2, TEXT("It walks at a round rock as high as its hips."), [] { Floor(nullptr, 6000); Block(TEXT("Sphere"), V(100, 0, 0), V(200, 200, 200)); });
	Along(TEXT("round/boulder"), 2, TEXT("It walks at a boulder higher than itself, a little off its middle."), [] { Floor(nullptr, 6000); Block(TEXT("Sphere"), V(200, 20, 50), V(400, 400, 400)); });
	Along(TEXT("round/pebble"), 1.5, TEXT("It walks over a round stone of 30 cm."), [] { Floor(nullptr, 6000); Block(TEXT("Sphere"), V(0, 0, 0), V(120, 120, 60)); });
	Along(TEXT("round/falls_on_a_ball"), 2, TEXT("It falls on a large ball, off its middle."), [] { Floor(nullptr, 6000); Block(TEXT("Sphere"), V(0, 0, 100), V(300, 300, 300)); }, V(40, 0, 400), {}, V(0, 0, 0));
	Along(TEXT("round/pipe"), 2, TEXT("It walks over a pipe that lies."), [] { Floor(nullptr, 6000); Block(TEXT("Cylinder"), V(50, 0, 0), V(80, 80, 800), FRotator(0, 0, 90)); });
	Along(TEXT("round/pipe_of_60"), 2, TEXT("It walks at a pipe that lies, its top 60 cm up."), [] { Floor(nullptr, 6000); Block(TEXT("Cylinder"), V(50, 0, 20), V(80, 80, 800), FRotator(0, 0, 90)); }, V(-300, 0, 0), [](AWalker&) { Loose(6, 30); });
	Along(TEXT("round/pipe_short"), 2, TEXT("It walks over a shorter pipe that lies."), [] { Floor(nullptr, 6000); Block(TEXT("Cylinder"), V(50, 0, 0), V(80, 80, 240), FRotator(0, 0, 90)); });
	Along(TEXT("round/pipe_short_of_45"), 2, TEXT("It walks at a shorter pipe that lies, its top 45 cm up."), [] { Floor(nullptr, 6000); Block(TEXT("Cylinder"), V(50, 0, 5), V(80, 80, 240), FRotator(0, 0, 90)); });

	// Crouching
	OnAFloor(TEXT("crouches/and_stands"), 1.8, TEXT("It crouches as it walks, and stands up again."), EDoes::Crouches);
	Along(TEXT("crouches/under_a_beam"), 3, TEXT("It crouches under a beam at 120 cm, and wants to stand up under it."), [] { Floor(nullptr, 6000); Block(TEXT("Cube"), V(300, 0, 220), V(500, 800, 200)); }, V(-150, 0, 0), [](AWalker& Is) { Is.Does = EDoes::CrouchesUnder; });

	// On what moves
	const auto Rides = [](const TCHAR* Name, double Seconds, const FString& Says, const FVector& Speed, const FRotator& Spin, const FVector& Way, const FVector& At = V(50, 0, 20), int32 BackAt = 90)
	{
		Scene(FString(TEXT("rides/")) + Name, Seconds, Says, [=]
		{
			Watch(TEXT("ferry"), Put<AFerry>(V(0, 0, 0), [&](AFerry& Is) { Is.Speed = Speed; Is.Spin = Spin; Is.BackAt = BackAt; }), TEXT("place turn"));
			Walks(At, {}, Way);
			Loose(12, 30);
		});
	};
	Rides(TEXT("along"), 2.5, TEXT("It stands on a platform that goes to and fro."), V(200, 0, 0), FRotator(0, 0, 0), V(0, 0, 0));
	Rides(TEXT("up"), 2.5, TEXT("It stands on a platform that goes up and down."), V(0, 0, 200), FRotator(0, 0, 0), V(0, 0, 0));
	Rides(TEXT("up_fast"), 2.5, TEXT("It stands on a platform that goes up fast and turns back."), V(0, 0, 800), FRotator(0, 0, 0), V(0, 0, 0), V(50, 0, 20), 60);
	Rides(TEXT("round"), 2.5, TEXT("It stands off the middle of a platform that turns."), V(0, 0, 0), FRotator(0, 60, 0), V(0, 0, 0), V(100, 0, 20));
	Rides(TEXT("walks_on_it"), 1, TEXT("It walks on a platform that goes the other way."), V(-200, 0, 0), FRotator(0, 0, 0), V(0.3, 0, 0), V(-100, 0, 20));
	Rides(TEXT("walks_off_it"), 2, TEXT("It walks off the side of a platform that goes."), V(300, 0, 0), FRotator(0, 0, 0), V(0, 1, 0), V(0, 50, 20));
	Scene(TEXT("rides/four_walk_off_it_fast"), 1.5, TEXT("Four walk off the sides of platforms that go at 600, each a little further on."), []
	{
		for (int32 i = 0; i < 4; i++)
		{
			Put<AFerry>(V(0, 2000 * i, 0), [](AFerry& Is) { Is.Speed = V(600, 0, 0); });
			AWalker* One = Put<AWalker>(V(0, 2000 * i + 50 + 3 * i, 110.15), [](AWalker& Is) { Is.Way = V(0, 1, 0); Is.WalksFrom = 11; });
			Watch(*FString::Printf(TEXT("walker%d"), i), One, TEXT("place Goes"));
		}
		Allow(TEXT("place"), 25, 2);
		Allow(TEXT("number"), 40, 2);
		From(6);
	});
	Rides(TEXT("tilts"), 1.5, TEXT("It stands on a platform that tilts."), V(0, 0, 0), FRotator(20, 0, 0), V(0, 0, 0), V(50, 0, 20));
	Scene(TEXT("rides/jumps_off_it"), 1.3, TEXT("It jumps up from a platform that goes: Unreal gives it the platform's speed."), []
	{
		Floor(nullptr, 6000);
		Put<AFerry>(V(0, 0, 50), [](AFerry& Is) { Is.Speed = V(300, 0, 0); });
		Walks(V(0, 0, 70), {}, V(0, 0, 0), EDoes::Jumps);
		Loose(10, 30);
	});
	Scene(TEXT("rides/is_run_into"), 2, TEXT("A platform as high as its knees runs into it as it stands."), []
	{
		Floor(nullptr, 6000);
		Watch(TEXT("ferry"), Put<AFerry>(V(-400, 0, 60), [](AFerry& Is) { Is.Speed = V(200, 0, 0); Is.BackAt = 1000; }), TEXT("place"));
		Walks(V(0, 0, 0), {}, V(0, 0, 0));
	});

	// Bodies
	for (const int32 Mass : { 10, 50, 500 })
	{
		Scene(FString::Printf(TEXT("pushes/a_crate_of_%d"), Mass), Mass == 50 ? 1 : 2, FString::Printf(TEXT("It walks into a crate of %d kg."), Mass), [Mass]
		{
			Floor(nullptr, 6000);
			AFreight* Box = Put<AFreight>(V(0, 0, 50.5), [Mass](AFreight& Is) { Is.Body->Mass = Mass; });
			Walks(V(-300, 0, 0), {});
			Watch(TEXT("crate"), Box, TEXT("place turn"));
			Allow(TEXT("place"), 25, 3);
			Allow(TEXT("turn"), 15, 3);
			Allow(TEXT("number"), 120, 3);
		});
	}
	Scene(TEXT("pushes/stands_on_a_crate"), 2, TEXT("It lands on a crate on a floor and stands on it."), []
	{
		Floor(nullptr, 6000);
		AFreight* Box = Put<AFreight>(V(0, 0, 50.5));
		Walks(V(10, 0, 200), {}, V(0, 0, 0));
		Watch(TEXT("crate"), Box, TEXT("place turn"));
	});
	Scene(TEXT("pushes/another"), 1.5, TEXT("It walks into another that stands."), []
	{
		Floor(nullptr, 6000);
		AWalker* Other = Put<AWalker>(V(0, 0, 90.15));
		Walks(V(-300, 0, 0), {});
		Watch(TEXT("other"), Other, TEXT("place"));
	});
	Scene(TEXT("pushes/lands_on_another"), 2, TEXT("It falls on another's head."), []
	{
		Floor(nullptr, 6000);
		Put<AWalker>(V(0, 0, 90.15));
		// Which way Unreal throws it off is a roll
		Watch(TEXT("walker"), Put<AWalker>(V(10, 0, 390)), TEXT("bGrounded Landings"));
		Allow(TEXT("flag"), 1, 4);
		Allow(TEXT("count"), 1, 4);
	});
}
