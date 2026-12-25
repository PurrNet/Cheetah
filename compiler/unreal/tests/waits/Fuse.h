// Methods that wait, in the match's time
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Fuse.generated.h"

USTRUCT()
struct FLit : public FMatchEvent
{
	GENERATED_BODY()

	UPROPERTY()
	int32 Rounds = 0;
};

UCLASS()
class ATarget : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Hp = 10;
	UPROPERTY() int32 Flashes = 0;

	void Hurt(int32 By);
	FMatchTask Flash(int32 Times);
};

UCLASS()
class AFuse : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) float Pause = 0.2f;
	UPROPERTY() int32 Age = 0;
	UPROPERTY() int32 Count = 0;
	UPROPERTY() bool bReady = false;
	UPROPERTY() int32 Asked = 0;
	UPROPERTY() TObjectPtr<ATarget> Target;
	UPROPERTY() FMatchTask Counting;

	SIMULATE() void Step();
	ON(Spawned) void Start();
	ON(Lit) FMatchTask Burn(const FLit& Lit);

	FMatchTask CountUp();
	FMatchTask Reload(int32 Rounds);
	FMatchTask Twice();
	FMatchTask Drain(ATarget* From);
	virtual FMatchTask Sound();
};

UCLASS()
class ALoudFuse : public AFuse
{
	GENERATED_BODY()

public:
	virtual FMatchTask Sound() override;
};
