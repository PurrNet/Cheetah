#pragma once
#include "Simulated.h"

class UInputAction;

// Beside several inputs of the game's, the Input Actions' and the screen's fields are in one of their own
USTRUCT() struct FMoveInput : public FMatchInput { GENERATED_BODY()  UPROPERTY() float Forward = 0; };
USTRUCT() struct FAimInput : public FMatchInput { GENERATED_BODY()  UPROPERTY() float Yaw = 0; };

UCLASS()
class APilot : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<UInputAction> JumpAction;
	UPROPERTY() float Facing = 0;
	UPROPERTY() int32 Jumps = 0;
	SIMULATE(WithOwner) void Turn(const FAimInput& Aim) { Facing = Aim.Yaw; }
	SIMULATE(WithOwner) void Jump(const FMoveInput& Move, const FAimInput& Aim)
	{
		if (Input::Started(JumpAction) && Move.Forward > Aim.Yaw) Jumps++;
		Hop();
	}
	void Hop() { if (Input::Triggered(JumpAction)) Jumps++; }
};
