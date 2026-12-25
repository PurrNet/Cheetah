#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Gantry.generated.h"

// FTransform, kept, given, changed and asked, and the FQuat and FVector it's made of. The editor test calls Work on an
// Actor no match has, where Unreal itself answers, and holds each line the match writes to it (CheckSaid in
// PurrBlueprintTest.cpp)
USTRUCT()
struct FStop
{
	GENERATED_BODY()

	UPROPERTY() FTransform Where;
	UPROPERTY() float Wait = 0.5f;
};

// What the crane puts down
UCLASS()
class AHeavyLoad : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FTransform Put;

	ON(Spawned) void Begin() { Put = GetActorTransform(); }
};

UCLASS()
class AGantry : public ASimulatedActor
{
	GENERATED_BODY()
public:
	static const FTransform Hook;

	UPROPERTY() TArray<FString> Said;
	UPROPERTY() FTransform Home = FTransform(FRotator(0, 90, 0), FVector(100, 0, 50), FVector(2));
	UPROPERTY() FTransform Plain;
	UPROPERTY() TArray<FTransform> Stops;
	UPROPERTY() FStop Last;

	SIMULATE() void Step()
	{
		if (Said.Num() > 0) return;
		Work();
		for (const FString& One : Said) { UE_LOG(LogTemp, Display, TEXT("%s"), *One); }
		SetActorTransform(Home);
		SetActorTransform(FTransform(FQuat(FVector(0, 0, 1), UE_HALF_PI), FVector(1, 2, 3)) * Home);
		const FTransform Now = GetActorTransform();
		const FVector Arm = GetActorTransform().TransformPosition(FVector(10, 0, 0));
		UE_LOG(LogTemp, Display, TEXT("at %s, its arm at %s"), *Now.ToString(), *Arm.ToString());
		Match::Spawn<AHeavyLoad>(Home);
		Match::Spawn<AHeavyLoad>(FTransform(FVector(5, 6, 7)));
		Match::Spawn<AHeavyLoad>(Now * Hook);
	}
	SIMULATE() void Told()
	{
		if (Match::Tick() < 3 || Match::Tick() > 4) return;
		for (AHeavyLoad* Crate : Match::FindAll<AHeavyLoad>()) UE_LOG(LogTemp, Display, TEXT("%s, put down at %s"), *Crate->GetActorTransform().ToString(), *Crate->Put.ToString());
		for (AHeavyLoad* Crate : Match::FindAll<AHeavyLoad>()) Crate->SetActorRelativeTransform(Last.Where);
	}
	void Work();

private:
	void Kept();
	void Asked();
	void Joined();
	void Turned();
	void Library();
	void Matrices();
	void Move(FTransform& What, const FVector& By) const { What.AddToTranslation(By); }
	void Say(const TCHAR* What, double Number) { Said.Add(FString::Printf(TEXT("%s %.2f"), What, Flat(Number))); }
	void Say(const TCHAR* What, const FVector& V) { Said.Add(FString::Printf(TEXT("%s %.2f %.2f %.2f"), What, Flat(V.X), Flat(V.Y), Flat(V.Z))); }
	void Say(const TCHAR* What, const FRotator& R) { Say(What, FVector(R.Pitch, R.Yaw, R.Roll)); }
	void Say(const TCHAR* What, const FQuat& Q)
	{
		const float Way = Q.W < 0 ? -1 : 1; // Q and -Q are one turn
		Said.Add(FString::Printf(TEXT("%s %.3f %.3f %.3f %.3f"), What, Flat(Q.X * Way), Flat(Q.Y * Way), Flat(Q.Z * Way), Flat(Q.W * Way)));
	}
	void Say(const TCHAR* What, const FTransform& T)
	{
		Say(What, T.GetLocation());
		Say(TEXT("  turned"), T.GetRotation());
		Say(TEXT("  sized"), T.GetScale3D());
	}
	void Say(const TCHAR* What, bool bIt) { Said.Add(FString::Printf(TEXT("%s %s"), What, bIt ? TEXT("yes") : TEXT("no"))); }
	static float Flat(float Number) { return FMath::Abs(Number) < 0.004f ? 0 : Number; } // No -0.00
};
