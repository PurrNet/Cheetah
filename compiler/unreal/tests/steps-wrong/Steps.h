#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Steps.generated.h"

UENUM()
enum class EWay : uint8 { Left, Right };

// More of what no C++ compiler takes, said as what it is
UCLASS()
class ASteps : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Count = 0;
	UPROPERTY() float Speed = 0;
	UPROPERTY() bool bOn = false;
	UPROPERTY() FVector Place;
	UPROPERTY() FString Text;
	UPROPERTY() EWay Way = EWay::Left;

	SIMULATE() void Steps()
	{
		Place++;
		--Text;
		bOn++;
		Way++;
		Count = ~Speed;
		auto Later;
	}

	int32 Next() { return ++Count; }

	SIMULATE() void Cases()
	{
		switch (Text)
		{
		default: break;
		}
		switch (Count)
		{
		case 1: break;
		case 1: break;
		case 2 - 1: break;
		case Next(): break;
		default: break;
		default: break;
		}
		switch (Count)
		{
		case Count: break;
		}
	}

	UPROPERTY() TOptional<int32> Goal;
	UPROPERTY() TArray<int32> Pool;

	SIMULATE() void Parts()
	{
		for (; Pool[0] > 0; Pool[0]--) Count++;
		for (int32 I = 0; I < 3; Next()) Count++;
		if (Goal.IsSet()) Count = Goal.GetValue();
	}
};
