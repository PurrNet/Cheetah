#pragma once
#include "Simulated.h"

USTRUCT()
struct FHook
{
	GENERATED_BODY()
	UPROPERTY(meta = (Position)) FVector At;
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FHook Hook;
	UPROPERTY(meta = (Rotation)) FRotator Turn;
	UPROPERTY(meta = (Rotation)) float Yaw = 0;
	UPROPERTY(meta = (Position)) int32 Row = 0;
	UPROPERTY(meta = (Position)) FString Where;
	UPROPERTY(meta = (Position, Rotation)) FVector Both;

	SIMULATE() void Move() { Yaw += 1; }
};
