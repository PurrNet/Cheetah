#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrGlideTest.generated.h"

USTRUCT()
struct FReading
{
	GENERATED_BODY()
	UPROPERTY() float Heat = 0;
	UPROPERTY() FVector At = FVector::ZeroVector;
};

USTRUCT()
struct FReadings
{
	GENERATED_BODY()
	UPROPERTY() TArray<FReading> All;
	UPROPERTY() FReading Best;
};

/** Has one reading in a variable of its own, in an array, in a map and in structs, each its tick's (PurrGlideTest.cpp). */
UCLASS()
class AGauge : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() FReading Own;
	UPROPERTY() FReadings Kept;
	UPROPERTY() TArray<FReading> Many;
	UPROPERTY() TMap<int32, FReading> ByPlace;

	SIMULATE() void Read();
};
