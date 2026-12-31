#pragma once

#include "CoreMinimal.h"
#include "Curves/CurveFloat.h"
#include "Simulated.h"
#include "Curves.generated.h"

// Values off a curve drawn in the class, by each way its keys go to the next
UCLASS()
class ACurved : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FRuntimeFloatCurve Linear;
	UPROPERTY(EditAnywhere) FRuntimeFloatCurve Cubic;
	UPROPERTY(EditAnywhere) FRuntimeFloatCurve Steps;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() float OnLinear = 0;
	UPROPERTY() float OnCubic = 0;
	UPROPERTY() float OnSteps = 0;
	SIMULATE() void Work()
	{
		Ticks++;
		const float At = (Ticks - 15) * 0.05f;
		OnLinear = Linear.GetRichCurveConst()->Eval(At);
		OnCubic = Cubic.GetRichCurveConst()->Eval(At);
		OnSteps = Steps.GetRichCurveConst()->Eval(At);
	}
};
