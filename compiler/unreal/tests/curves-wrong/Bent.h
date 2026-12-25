// What a curve isn't asked in the match
#pragma once

#include "Curves/CurveFloat.h"
#include "Curves/CurveLinearColor.h"
#include "Curves/CurveVector.h"
#include "Simulated.h"
#include "Bent.generated.h"

UCLASS()
class ABent : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) FRuntimeFloatCurve Speed;
	UPROPERTY(EditAnywhere) FRichCurve Rich;
	UPROPERTY(EditAnywhere) TObjectPtr<UCurveFloat> Curve;
	UPROPERTY(EditAnywhere) TObjectPtr<UCurveVector> Path;
	UPROPERTY(EditAnywhere) TObjectPtr<UCurveLinearColor> Tint;
	UPROPERTY() float Now = 0;

	SIMULATE() void Think()
	{
		Speed.GetRichCurve()->AddKey(1, 2);
		Rich.Keys[0].Value = 3;
		Rich.Reset();
		Curve->FloatCurve.UpdateOrAddKey(1, 2);
		Now = Speed.EditorCurveData.Eval(1);
		Now = Curve->GetVectorValue(1).X;
		Now = Path->GetFloatValue(1);
		Now = Speed.Eval(1);
		Now = Tint->GetLinearColorValue(1).R;
		UCurveFloat* Made = NewObject<UCurveFloat>(this);
		Path = Curve;
		Now = Rich;
	}
};
