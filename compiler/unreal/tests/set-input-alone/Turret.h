#pragma once
#include "Simulated.h"

// With no Input Action beside it, the input has no Sample: plain code's is all there is
USTRUCT(BlueprintType)
struct FAim : public FMatchInput
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Yaw = 45;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bFire = false;
};

UCLASS()
class ATurret : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float Facing = 0;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Aim(const FAim& In)
	{
		Facing = In.Yaw;
		Ticks++;
		if (Ticks == 3) UE_LOG(LogTemp, Display, TEXT("facing %.1f, firing %d"), Facing, In.bFire);
	}
};
