// Curves: a UCurveFloat's, a UCurveVector's and a UCurveLinearColor's asset, and a FRuntimeFloatCurve and its like drawn in
// Details, each read at a time
#pragma once

#include "Curves/CurveFloat.h"
#include "Curves/CurveLinearColor.h"
#include "Curves/CurveVector.h"
#include "Engine/DataAsset.h"
#include "Simulated.h"
#include "Ramp.generated.h"

UCLASS()
class URampSpec : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) FRuntimeFloatCurve Falloff;
	UPROPERTY(EditAnywhere) TObjectPtr<UCurveFloat> Recoil;
};

USTRUCT()
struct FRampStep
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) FRuntimeFloatCurve Rise;
	UPROPERTY(EditAnywhere) int32 Ticks = 0;
};

UCLASS()
class ARamp : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TArray<FRuntimeFloatCurve> Drawn;
	UPROPERTY(EditAnywhere) TObjectPtr<UCurveFloat> Curve;
	UPROPERTY(EditAnywhere) TObjectPtr<UCurveVector> Path;
	UPROPERTY(EditAnywhere) FRuntimeVectorCurve Way;
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<UCurveLinearColor>> Glows;
	UPROPERTY(EditAnywhere) TArray<FRuntimeCurveLinearColor> Tints;
	UPROPERTY(EditAnywhere) FRichCurve Rich;
	UPROPERTY(EditAnywhere) TObjectPtr<URampSpec> Spec;
	UPROPERTY(EditAnywhere) FRampStep Step;
	UPROPERTY(EditAnywhere) bool bSays = true;
	UPROPERTY() FRuntimeFloatCurve Now;
	UPROPERTY() TArray<float> Values; // What it reads, for a test to hold to Unreal's own
	UPROPERTY() TArray<FVector> Places;
	UPROPERTY() TArray<FLinearColor> Colors;
	UPROPERTY() float Sent = 0;

	SIMULATE() void Think();
	void Work();
	COMMAND(WithSender) void Use(FPlayerID Sender, const UCurveFloat* Of, const FRuntimeFloatCurve& And, float Time)
	{
		Now = And;
		Sent = Shot(Of, Time) + At(And, Time);
	}
	float At(const FRuntimeFloatCurve& Of, float Time) const { return Of.GetRichCurveConst()->Eval(Time); }
	float Shot(const UCurveFloat* Of, float Time) const { return Of ? Of->GetFloatValue(Time) : -1.0f; }
};
