#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Sums.generated.h"

// Unreal's own math in the match. The editor test calls Work on an Actor no match has, where Unreal itself answers, and
// holds each of the match's answers to it (CheckSums in PurrBlueprintTest.cpp)
UCLASS()
class ASums : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<float> Numbers;
	UPROPERTY() TArray<FVector> Places;
	UPROPERTY() TArray<int32> Wholes;
	UPROPERTY() FRotator Rate = FRotator(0, 540, 0); // More than a turn, as a speed may be
	UPROPERTY() FRotator Look;

	SIMULATE() void Step()
	{
		if (Numbers.Num() == 0) Work();
	}
	void Work();
	void Vectors(float X);
	void Turns(float X);
	void Angles(const FRotator& R);
};
