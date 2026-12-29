#pragma once

#include "PurrPathFollowing.h"
#include "Shown.generated.h"

// Code of this machine's alone: it reads where one goes, and can't send it
UCLASS()
class AShown : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrPathFollowing> Path;
	UPROPERTY() TObjectPtr<AShown> Foe;

	virtual void Tick(float Delta) override
	{
		Super::Tick(Delta);
		Path->MoveToActor(Foe, 150);
		Path->MoveToLocation(FVector(0, 0, 0));
		Path->StopMovement();
		Path->PauseMove();
		Path->ResumeMove();
		Path->AcceptanceRadius = 20;
		if (Path->GetMoveStatus() == EMoveStatus::Moving && !Path->HasPartialPath() && Path->GetPathPoints().Num()) SetActorHiddenInGame(Path->DidMoveReachGoal());
	}

	SIMULATE() void Chase() { Path->MoveToActor(Foe, 150); }
};
