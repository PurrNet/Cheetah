#pragma once

#include "CoreMinimal.h"
#include "PurrPathFollowing.h"
#include "Passer.generated.h"

// Walks to a place that another comes from, by the plugin's Purr Character Movement (--library)
UCLASS()
class APasser : public ASimulatedActor
{
	GENERATED_BODY()
public:
	APasser();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() int32 Lane = 0;
	UPROPERTY() FVector Goal = FVector::ZeroVector;
	UPROPERTY() bool bStands = false;
	UPROPERTY() int32 OnAt = -1; // The tick it begins to go around others
	UPROPERTY() int32 OffAt = -1;
	UPROPERTY() TObjectPtr<APasser> Other;
	UPROPERTY() float Nearest = 100000; // It was to the other
	UPROPERTY() float Aside = 0; // It went from the straight line
	UPROPERTY() float Fastest = 0;
	UPROPERTY() bool bThere = false;

	ON(Spawned) void Meet()
	{
		if (Other) Other->Other = this;
	}
	SIMULATE() void Walk();
	ON_CHANGED(bThere) void Arrived() { Say(TEXT("is there")); }
	void Say(const TCHAR* What) const;
};

// Goes there by a Purr Path Following
UCLASS()
class APathPasser : public APasser
{
	GENERATED_BODY()
public:
	APathPasser();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrPathFollowing> Path;

	UPROPERTY() bool bToOther = false;

	ON(Spawned) void Begin()
	{
		if (bToOther) Path->MoveToActor(Other);
		else Path->MoveToLocation(Goal);
	}
	ON(MoveCompleted) void Came(const FMoveCompleted& Move) { Say(Move.Result == EMoveResult::Success ? TEXT("came by its path") : TEXT("was held up")); }
};

// What the groups of the movement say, by each of the ways C++ and a Blueprint have
UCLASS()
class AGrouped : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AGrouped();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() FNavAvoidanceMask Kept;
	UPROPERTY() bool bHides = true;

	ON(Spawned) void Begin();
	FNavAvoidanceMask Of(int32 Group) const;
};
