#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Ward.generated.h"

// A plate with an eye over it that sees what stands there, where the eye generates overlap events
UCLASS()
class AWard : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AWard();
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
class ADeafWard : public AWard
{
	GENERATED_BODY()
public:
	ADeafWard();
};

// Stands on a ward, and is seen by it where its own box generates overlap events too
UCLASS()
class AVisitor : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AVisitor();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Box;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) bool bHides = false;
	UPROPERTY(EditAnywhere) TObjectPtr<AWard> Wakes; // Another's, by what a function is handed
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Step();
	static void Turn(UPrimitiveComponent* What, bool bOn);
};
