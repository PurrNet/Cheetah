#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Pilot.generated.h"

class UInputAction;

// Enhanced Input's actions, by the property that holds each or by the asset itself, as a Blueprint's node has it
UCLASS()
class APilot : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category = "Input") TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(EditAnywhere, Category = "Input") UInputAction* JumpAction;
	UPROPERTY() FVector Went;
	UPROPERTY() int32 Jumps = 0;
	UPROPERTY() int32 Held = 0;
	UPROPERTY() float Lift = 0;
	SIMULATE(WithOwner) void Fly();
	void Climb();
};

UCLASS()
class AAce : public APilot
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Rolls = 0;
	SIMULATE(WithOwner) void Roll();
};
