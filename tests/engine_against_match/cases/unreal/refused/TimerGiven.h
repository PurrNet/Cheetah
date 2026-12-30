#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "TimerManager.h"
#include "TimerGiven.generated.h"

// A timer whose function is given a value
UCLASS()
class ATimerGiven : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Rings = 0;
	UPROPERTY() FTimerHandle Handle;
	SIMULATE() void Go()
	{
		Ticks++;
		if (Ticks == 5) GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateUObject(this, &ATimerGiven::RingBy, 5), 0.25f, true);
	}
	void RingBy(int32 By) { Rings += By; }
};
