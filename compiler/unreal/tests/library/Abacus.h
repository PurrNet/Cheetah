#pragma once

#include "CoreMinimal.h"
#include "Kismet/KismetMathLibrary.h"
#include "Simulated.h"
#include "Abacus.generated.h"

// An enum of a namespace's, as Unreal's older ones are written
namespace EBead
{
	enum Type : int
	{
		Red,
		Green,
	};
}

// UKismetMathLibrary's functions, which Blueprint's math nodes are, and the rest of FMath, FVector, FVector2D and FQuat. The
// editor test holds each line the match writes to Unreal's own (CheckSaid in PurrBlueprintTest.cpp)
UCLASS()
class AAbacus : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<FString> Said;
	UPROPERTY() TEnumAsByte<EEasingFunc::Type> Easing = EEasingFunc::SinusoidalInOut;
	UPROPERTY() float Eased = 0;

	SIMULATE() void Step()
	{
		if (Said.Num() > 0) return;
		Work();
		for (const FString& One : Said) { UE_LOG(LogTemp, Display, TEXT("%s"), *One); }
	}
	void Work();

private:
	void Numbers();
	void Eases();
	void Averages();
	void Lists();
	void Ways();
	void Boxes();
	void Vectors();
	void Pairs();
	void Quats();
	void Edges();
	void Sides();
	static int64 Wide(int32 Number) { return Number; }
	static float Part(float Of) { return Of / 2; }
	static constexpr float Full = 4;
	static constexpr int32 Fours = 4;
	static float Beads(EBead::Type Which) { return Which == EBead::Green ? 2.0f : 1.0f; }
	void Say(const TCHAR* What, double Number) { Said.Add(FString::Printf(TEXT("%s %.2f"), What, Flat(Number))); }
	void Say(const TCHAR* What, const FVector& V) { Said.Add(FString::Printf(TEXT("%s %.2f %.2f %.2f"), What, Flat(V.X), Flat(V.Y), Flat(V.Z))); }
	void Say(const TCHAR* What, const FVector2D& V) { Say(What, FVector(V.X, V.Y, 0)); }
	void Say(const TCHAR* What, const FRotator& R) { Say(What, FVector(R.Pitch, R.Yaw, R.Roll)); }
	void Say(const TCHAR* What, const FQuat& Q) { Said.Add(FString::Printf(TEXT("%s %.3f %.3f %.3f %.3f"), What, Flat(Q.X), Flat(Q.Y), Flat(Q.Z), Flat(Q.W))); }
	void Say(const TCHAR* What, const FTransform& T)
	{
		Say(What, T.GetLocation());
		Say(TEXT("  turned"), T.Rotator());
	}
	void Say(const TCHAR* What, int32 Number) { Said.Add(FString::Printf(TEXT("%s %d"), What, Number)); }
	void Say(const TCHAR* What, bool bIt) { Said.Add(FString::Printf(TEXT("%s %s"), What, bIt ? TEXT("yes") : TEXT("no"))); }
	static float Flat(float Number) { return FMath::Abs(Number) < 0.004f ? 0 : Number; } // No -0.00
};
