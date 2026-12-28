#pragma once
#include "CoreMinimal.h"
#include "Simulated.h"
#include "Bomb.generated.h"

// A method is handed no code: its parameter is what's said, once, and not that it takes no value
USTRUCT()
struct FFuse
{
	GENERATED_BODY()

	UPROPERTY() float Left = 1.0f;

	void Step(TFunctionRef<void()> Done)
	{
		Left -= Match::DeltaTime();
		if (Left <= 0.0f) Done();
	}

	void Warn(int32 At, TFunction<void(int32, bool)> Told)
	{
		Left -= Match::DeltaTime();
		if (Left <= 0.0f) Told(At, true);
	}
};

UCLASS()
class ABomb : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FFuse Fuse;
	UPROPERTY() int32 Hits = 0;

	SIMULATE() void Step();
};
