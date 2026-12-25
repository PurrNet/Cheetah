#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Crane.generated.h"

// Where its Tick puts what it places itself: a correction is eased out of these, as of the Actor's own place
UCLASS()
class ACrane : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, meta = (Position)) FVector Tip = FVector(0, 0, 300);
	UPROPERTY(meta = (ToolTip = "Rotation", Rotation)) FQuat Turn = FQuat::Identity;
	UPROPERTY(meta = (Position)) FVector2D Shadow;
	UPROPERTY(meta = (Position)) float Height = 0;
	UPROPERTY(meta = (ToolTip = "Position")) FVector Aim;

	SIMULATE() void Swing()
	{
		const float Turned = Match::Time() * 90;
		Turn = FRotator(0, Turned, 0).Quaternion();
		Tip = Turn.RotateVector(FVector(400, 0, 300));
		Shadow = FVector2D(Tip.X, Tip.Y);
		Height = Tip.Z;
		Aim = Tip;
	}
};
