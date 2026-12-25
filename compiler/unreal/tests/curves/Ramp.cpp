#include "Ramp.h"

void ARamp::Think()
{
	if (Match::Tick() != 2)
	{
		return;
	}
	Work();
	Now = Drawn[Drawn.Num() - 1];
	if (!bSays)
	{
		return;
	}
	for (const float Value : Values)
	{
		UE_LOG(LogTemp, Display, TEXT("%.4f"), Value);
	}
	for (const FVector& Place : Places)
	{
		UE_LOG(LogTemp, Display, TEXT("%s"), *Place.ToString());
	}
	for (const FLinearColor& Color : Colors)
	{
		UE_LOG(LogTemp, Display, TEXT("%.4f %.4f %.4f %.4f"), Color.R, Color.G, Color.B, Color.A);
	}
}

void ARamp::Work()
{
	for (const FRuntimeFloatCurve& One : Drawn)
	{
		for (float Time = -2.5f; Time < 5; Time += 0.25f)
		{
			Values.Add(At(One, Time));
		}
	}
	const float Times[] = { -1, 0, 0.3f, 1, 2 };
	for (const float Time : Times)
	{
		Values.Add(Shot(Curve, Time));
		Values.Add(Shot(Spec->Recoil, Time));
		Values.Add(Spec->Falloff.GetRichCurveConst()->Eval(Time, 7));
		Values.Add(Step.Rise.GetRichCurve()->Eval(Time));
		Values.Add(Rich.Eval(Time, 3) + Curve->FloatCurve.Eval(Time));
		Places.Add(Path->GetVectorValue(Time));
		Places.Add(Way.GetValue(Time));
		for (const UCurveLinearColor* Glow : Glows)
		{
			Colors.Add(Glow->GetLinearColorValue(Time));
			Colors.Add(Glow->GetClampedLinearColorValue(Time));
			Colors.Add(Glow->GetUnadjustedLinearColorValue(Time));
		}
		for (const FRuntimeCurveLinearColor& Tint : Tints)
		{
			Colors.Add(Tint.GetLinearColorValue(Time));
		}
	}
	float From = 0, To = 0;
	Curve->GetTimeRange(From, To);
	Values.Add(From);
	Values.Add(To);
	Values.Add(Rich.GetNumKeys());
	Values.Add(Rich.IsEmpty() ? 1 : 0);
}
