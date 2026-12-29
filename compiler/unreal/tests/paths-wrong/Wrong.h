#pragma once

#include "PurrPathFollowing.h"
#include "Wrong.generated.h"

// What's asked wrong of a Purr Path Following and of an Actor's ground
UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrPathFollowing> Path;
	UPROPERTY() TObjectPtr<AWrong> Foe;
	UPROPERTY() int32 Hits = 0;
	UPROPERTY() TObjectPtr<AAIController> AIController;

	SIMULATE() void Run()
	{
		Path->MoveToActor(FVector(0, 0, 0));
		Path->MoveToLocation(Foe);
		Path->MoveTo(Foe);
		Path->Status = EMoveStatus::Idle;
		AIController->MoveToActor(Foe);
		FMatchNavigation::SetGround(this);
		FMatchNavigation::SetGround(this, FMatchMesh());
		FMatchNavigation::SetGround(Hits, FMatchNavMesh());
	}

	// One that's only just spawned hears where to go once it's in the match
	SIMULATE() void Makes()
	{
		AWrong* Made = Match::Spawn<AWrong>(FVector::ZeroVector);
		Made->Path->AcceptanceRadius = 50;
		Made->Path->MoveToActor(Foe);
	}

	ON(MoveCompleted) void Arrived(const FMoveCompleted& Move)
	{
		if (Move.Result == EPathFollowingResult::Success) Hits += 1;
	}
};
