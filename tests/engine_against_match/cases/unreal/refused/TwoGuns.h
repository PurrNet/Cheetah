#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "TwoGuns.generated.h"

// A component that an Actor has two of
UCLASS(meta = (BlueprintSpawnableComponent))
class UGun : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) int32 Each = 1;
	UPROPERTY() int32 Shots = 0;
	SIMULATE() void Go() { Shots += Each; }
};

UCLASS()
class ATwoGuns : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ATwoGuns()
	{
		Left = CreateDefaultSubobject<UGun>(TEXT("Left"));
		Right = CreateDefaultSubobject<UGun>(TEXT("Right"));
		Right->Each = 3;
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UGun> Left;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UGun> Right;
};
