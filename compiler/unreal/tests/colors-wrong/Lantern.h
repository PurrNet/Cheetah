#pragma once

#include "Kismet/KismetMathLibrary.h"
#include "Simulated.h"
#include "Lantern.generated.h"

UCLASS()
class ALantern : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() FLinearColor Glow = FLinearColor::White;
	UPROPERTY() FColor Paint;

	SIMULATE() void Light()
	{
		Glow = FLinearColor::MakeRandomColor();
		Paint = FColor::MakeRandomSeededColor(7);
		UKismetMathLibrary::LinearColor_SetRandomHue(Glow);
		Glow.Brighten(2);
		Paint = Glow;
		Glow = FLinearColor::MakeFromHSV(1, 2, 3);
		const float Red = Glow[0];
		if (Red > 1) Paint = 0xFF00FF;
	}
};
