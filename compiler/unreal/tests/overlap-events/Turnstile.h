#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Turnstile.generated.h"

// A plate with an eye over it that sees what stands there, where the eye generates overlap events
UCLASS()
class ATurnstile : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ATurnstile();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Plate;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Eye;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) int32 Number = 1;
	UPROPERTY(EditAnywhere) bool bMuted = false;
	UPROPERTY() int32 In = 0;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Step();
	// Its eye is a Part, which is there after these lines ran
	ON(EarlySpawned) void Begins() { if (bMuted) Eye->SetGenerateOverlapEvents(false); }
	ON(Touched) void Enter(const FTouched& Touch);
	ON(Parted) void Leave(const FParted& Touch);
};

// One whose eye generates none as it's made
UCLASS()
class ADeafTurnstile : public ATurnstile
{
	GENERATED_BODY()
public:
	ADeafTurnstile();
};

// Stands on a turnstile, and is seen by it where its own box generates overlap events too
UCLASS()
class ABystander : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ABystander();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Box;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) bool bHides = false;
	UPROPERTY(EditAnywhere) TObjectPtr<ATurnstile> Wakes; // Another's, by what a function is handed
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Step();
	static void Turn(UPrimitiveComponent* What, bool bOn);
};
