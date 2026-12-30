#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Numbers.generated.h"

// FMath of a number that goes from -6 to 6, a value a tick
UCLASS()
class ANumbers : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Round = 0;
	UPROPERTY() int32 RoundHalf = 0;
	UPROPERTY() int32 Floor = 0;
	UPROPERTY() int32 Ceil = 0;
	UPROPERTY() int32 Trunc = 0;
	UPROPERTY() int32 Whole = 0;
	UPROPERTY() float Frac = 0;
	UPROPERTY() float Fractional = 0;
	UPROPERTY() float Mod = 0;
	UPROPERTY() float ModOdd = 0;
	UPROPERTY() float Wrap = 0;
	UPROPERTY() float Clamped = 0;
	UPROPERTY() float Sign = 0;
	UPROPERTY() float Lerped = 0;
	UPROPERTY() float Eased = 0;
	UPROPERTY() float EasedIn = 0;
	UPROPERTY() float Smooth = 0;
	UPROPERTY() float Mapped = 0;
	UPROPERTY() float MappedClamped = 0;
	UPROPERTY() float Percent = 0;
	UPROPERTY() float Snapped = 0;
	UPROPERTY() float Powered = 0;
	UPROPERTY() float Rooted = 0;
	UPROPERTY() float Logged = 0;
	UPROPERTY() float Exped = 0;
	UPROPERTY() float Sine = 0;
	UPROPERTY() float Cosine = 0;
	UPROPERTY() float Tangent = 0;
	UPROPERTY() float ArcSine = 0;
	UPROPERTY() float ArcTangent = 0;
	UPROPERTY() float ArcTangent2 = 0;
	UPROPERTY() bool bNear = false;
	UPROPERTY() bool bZero = false;

	SIMULATE() void Work()
	{
		Ticks++;
		const float X = (Ticks - 30) * 0.2f;
		Round = FMath::RoundToInt(X * 1.7f);
		RoundHalf = FMath::RoundToInt((Ticks - 30) * 0.5f);
		Floor = FMath::FloorToInt(X);
		Ceil = FMath::CeilToInt(X);
		Trunc = FMath::TruncToInt(X);
		Whole = int32(X * 3);
		Frac = FMath::Frac(X);
		Fractional = FMath::Fractional(X);
		Mod = FMath::Fmod(X, 1.5f);
		ModOdd = FMath::Fmod(X * 100, 7.3f);
		Wrap = FMath::Wrap(X, -1.0f, 2.0f);
		Clamped = FMath::Clamp(X, -1.0f, 2.0f);
		Sign = FMath::Sign(X);
		Lerped = FMath::Lerp(10.0f, 20.0f, X);
		Eased = FMath::InterpEaseInOut(0.0f, 10.0f, FMath::Clamp(X, 0.0f, 1.0f), 2.0f);
		EasedIn = FMath::InterpEaseIn(0.0f, 10.0f, FMath::Clamp(X, 0.0f, 1.0f), 3.0f);
		Smooth = FMath::SmoothStep(-2.0f, 3.0f, X);
		Mapped = FMath::GetMappedRangeValueUnclamped(FVector2D(-1, 1), FVector2D(10, 30), X);
		MappedClamped = FMath::GetMappedRangeValueClamped(FVector2D(-1, 1), FVector2D(10, 30), X);
		Percent = FMath::GetRangePct(-2.0f, 6.0f, X);
		Snapped = FMath::GridSnap(X, 0.75f);
		Powered = FMath::Pow(FMath::Abs(X), 1.3f);
		Rooted = FMath::Sqrt(FMath::Abs(X));
		Logged = FMath::Loge(FMath::Abs(X) + 0.1f);
		Exped = FMath::Exp(X * 0.5f);
		Sine = FMath::Sin(X) * 100;
		Cosine = FMath::Cos(X) * 100;
		Tangent = FMath::Tan(X * 0.2f) * 100;
		ArcSine = FMath::Asin(FMath::Clamp(X / 6, -1.0f, 1.0f)) * 100;
		ArcTangent = FMath::Atan(X) * 100;
		ArcTangent2 = FMath::Atan2(X, -1.0f) * 100;
		bNear = FMath::IsNearlyEqual(X, 1.0f, 0.3f);
		bZero = FMath::IsNearlyZero(X);
	}
};
