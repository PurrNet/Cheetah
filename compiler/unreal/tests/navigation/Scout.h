#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Scout.generated.h"

/** Walks the ground a level's Nav Mesh Bounds Volume has made, with nothing of its own to walk it by. */
UCLASS()
class AScout : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FVector Goal = FVector(700, 500, 0);
	UPROPERTY(EditAnywhere) FName Kind = TEXT("LARGE");
	UPROPERTY(EditAnywhere) FMatchNavAgent Big;
	UPROPERTY() TArray<FVector> Corners;
	UPROPERTY() EPathStatus Way = EPathStatus::Invalid;
	UPROPERTY() FVector Stop = FVector::ZeroVector;
	UPROPERTY() int32 Steps = 0;

	ON(Spawned) void Look();
	SIMULATE() void Walk();

private:
	void Say(const FString& What, EPathStatus Status) const;
	bool Sees(const FVector& There) const;
};
