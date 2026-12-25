// The match's timers and this machine's own, in one class
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "TimerManager.h"
#include "Shown.generated.h"

UCLASS()
class AShown : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Hp = 10;
	UPROPERTY() float BurningLeft = 0;
	UPROPERTY() FTimerHandle Burning;
	UPROPERTY() TArray<FTimerHandle> Many;
	UPROPERTY() FTimerHandle Blinking; // This machine's own, which the match has nothing of
	FTimerHandle Fading;

	ON(Spawned) void Start();
	SIMULATE() void Step();
	void Burn();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void Blink();
	void Fade();
};
