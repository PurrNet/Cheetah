#pragma once
#include "CoreMinimal.h"
#include "Simulated.h"
#include "Modules.generated.h"

// Structs with methods that several Actors share
USTRUCT(BlueprintType)
struct FCooldown
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) float Length = 1.0f;
	UPROPERTY() float Left = 0.0f;

	void Step()
	{
		if (Left > 0.0f) Left -= Match::DeltaTime();
	}

	bool Use()
	{
		if (Left > 0.0f) return false;
		Left = Length;
		return true;
	}

	int32 Scratch(int32 Times)
	{
		Uses += Times;
		return Uses;
	}

	UPROPERTY() int32 Uses = 0;
};

// One that holds others, and is handed the Actor it's on, of whatever class
USTRUCT(BlueprintType)
struct FLeash
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) FCooldown Pull;
	UPROPERTY() TObjectPtr<ASimulatedActor> Last;
	UPROPERTY() FVector Home = FVector::ZeroVector;
	UPROPERTY() int32 Pulls = 0;

	void Step(ASimulatedActor* Owner);
};
