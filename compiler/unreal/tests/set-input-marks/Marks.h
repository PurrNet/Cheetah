#pragma once
#include "Simulated.h"

// What a late player's guessed input does with a field, said wrong
USTRUCT()
struct FSteer : public FMatchInput
{
	GENERATED_BODY()
	UPROPERTY(meta = (Absolute, DontExtrapolate)) float Wheel = 0;
	UPROPERTY(meta = (DontExtrapolate, DontExtrapolate)) bool bHorn = false;
	UPROPERTY(meta = (DontPredict)) bool bBoost = false;
	UPROPERTY(meta = (ToolTip = "Absolute")) float Pedal = 0;
	UPROPERTY(meta = (Accumulate, Absolute)) FVector2D Look = FVector2D::ZeroVector;
	UPROPERTY(meta = (Accumulate)) FPlayerID Whose;
};

UCLASS()
class AKart : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float Speed = 0;
	SIMULATE() void Drive(const FSteer& In) { Speed = In.Wheel + In.Pedal + (In.bHorn ? 1 : 0); }
};
