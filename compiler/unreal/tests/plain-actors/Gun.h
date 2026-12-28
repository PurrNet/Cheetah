#pragma once

#include "CoreMinimal.h"
#include "Engine/TargetPoint.h"
#include "Simulated.h"
#include "Gun.generated.h"

// What this shows, and simulated code has nothing of
class ALampPost : public AActor
{
public:
	int32 Lit = 0;
};

USTRUCT()
struct FStop
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere) TObjectPtr<AActor> At;
	UPROPERTY(EditAnywhere) float Waits = 1;
};

UCLASS()
class AGun : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<ATargetPoint> Muzzle;
	UPROPERTY(EditAnywhere) TObjectPtr<AActor> Lift;
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<AActor>> Path;
	UPROPERTY(EditAnywhere) TMap<TObjectPtr<AActor>, int32> Worth;
	UPROPERTY(EditAnywhere) FStop Stop;
	UPROPERTY(EditAnywhere) TObjectPtr<AActor> Seen;   // This machine's: only Tick names it
	UPROPERTY(EditAnywhere) TObjectPtr<ALampPost> Lamp;
	UPROPERTY() FVector Fired;
	UPROPERTY() int32 Ticks = 0;

	virtual void Tick(float Delta) override;
	SIMULATE() void Work();
	ON_CHANGED(Lift) void Lifted(AActor* Was) { UE_LOG(LogTemp, Display, TEXT("lift changed, had one %d"), Was != nullptr); }
	float Far(const AActor* From, AActor* To) const { return FVector::Dist(From->GetActorLocation(), To->GetActorLocation()); }
};
