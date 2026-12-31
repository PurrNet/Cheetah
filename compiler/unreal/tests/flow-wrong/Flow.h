#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Flow.generated.h"

UENUM()
enum class EWay : uint8 { Left, Right };

// Lines no C++ compiler takes, in a file that's played before one has read it: each is said as what it is
UCLASS()
class AFlow : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Count = 0;
	UPROPERTY() FString Text;
	UPROPERTY() EWay Way = EWay::Left;

	SIMULATE() void NoLoop()
	{
		if (Count > 3) break;
		Count++;
	}

	SIMULATE() void NoRound()
	{
		switch (Count)
		{
		case 1: continue;
		}
	}

	// The loop is around the lambda, and not in it
	SIMULATE() void LambdaOfItsOwn()
	{
		for (int32 I = 0; I < 3; I++)
		{
			auto Leaves = [&]() { break; };
			Leaves();
		}
	}

	// What is right beside them
	SIMULATE() void Right()
	{
		while (Count > 5)
		{
			switch (Way)
			{
			case EWay::Left: Count--; continue;
			case EWay::Right: break;
			}
			if (Count == 7) break;
			Count -= 2;
		}
		do
		{
			for (const TCHAR Letter : Text)
			{
				if (Letter == 'a') continue;
				break;
			}
		} while (false);
	}
};
