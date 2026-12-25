#pragma once

#include "CoreMinimal.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Marksman.generated.h"

UCLASS()
class ARunner : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Hits = 0;

	SIMULATE() void Run() { AddActorWorldOffset(FVector(0, 100, 0)); }
};

UCLASS()
class AMarksman : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<ARunner> Target;
	UPROPERTY() int32 Steps = 0;

	SIMULATE(WithOwner) void Fire();
	bool Shoot(const FMatchRewind& Past, const FVector& From, FHitResult& Hit) const;
	void Sweep(FVector From);
};
