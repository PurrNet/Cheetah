#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Components/SkeletalMeshComponent.h"
#include "PurrAnimator.h"
#include "Simulated.h"
#include "PurrAnimCurvesTest.generated.h"

/** A Notify State of any name, that says where Unreal begins and ends it. */
UCLASS()
class USaysItLasts : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Test") FString Called;
	UPROPERTY(EditAnywhere, Category = "Test") float Power = 0;

	/** What's said goes here, of this mesh alone. */
	static inline TArray<FString>* Said = nullptr;
	static inline const USkeletalMeshComponent* Of = nullptr;
	static inline int32 Step = 0;

	virtual FString GetNotifyName_Implementation() const override { return Called; }
	virtual void NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase*, float, const FAnimNotifyEventReference&) override { Say(Mesh, FString::Printf(TEXT("%d %s begins with %.1f"), Step, *Called, Power)); }
	virtual void NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase*, const FAnimNotifyEventReference&) override { Say(Mesh, FString::Printf(TEXT("%d %s ends"), Step, *Called)); }

private:
	void Say(const USkeletalMeshComponent* Mesh, const FString& What) const { if (Said && Mesh == Of) Said->Add(What); }
};

USTRUCT(BlueprintType)
struct FSlashBegin : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() float Power = 1;
};

USTRUCT(BlueprintType)
struct FSlashEnd : public FMatchEvent
{
	GENERATED_BODY()
};

/** Shorter than a tick. */
USTRUCT(BlueprintType)
struct FFlickBegin : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() float Power = 1;
};

USTRUCT(BlueprintType)
struct FFlickEnd : public FMatchEvent
{
	GENERATED_BODY()
};

/** To the end of a loop. */
USTRUCT(BlueprintType)
struct FWhirlBegin : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() float Power = 1;
};

USTRUCT(BlueprintType)
struct FWhirlEnd : public FMatchEvent
{
	GENERATED_BODY()
};

/** All the way around one. */
USTRUCT(BlueprintType)
struct FHumBegin : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() float Power = 1;
};

USTRUCT(BlueprintType)
struct FHumEnd : public FMatchEvent
{
	GENERATED_BODY()
};

/** Said by the states of its machine. */
USTRUCT(BlueprintType)
struct FJabbed : public FMatchEvent
{
	GENERATED_BODY()
};

USTRUCT(BlueprintType)
struct FStoodUp : public FMatchEvent
{
	GENERATED_BODY()
};

/** Reads its animations' curves each tick, and hears their Notify States. */
UCLASS()
class ACurver : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ACurver();

	UPROPERTY(VisibleAnywhere, Category = "Curver")
	TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, Category = "Curver")
	TObjectPtr<UPurrAnimatorComponent> Animator;

	UPROPERTY() int32 Steps = 0;
	UPROPERTY() TArray<float> Reach;
	UPROPERTY() TArray<float> Fist;
	UPROPERTY() TArray<float> Lean;
	UPROPERTY() TArray<float> Grip;
	UPROPERTY() TArray<float> Twist;
	UPROPERTY() TArray<FString> Heard;
	UPROPERTY() TArray<FString> Went;

	/** On for some ticks and off for some, each Part at others. */
	static bool IsOn(int32 Step, int32 Part, int32 Every) { return Step > 10 && (Step / Every * 7919 + Part * 104729) % 97 > 55; }
	static float PaceAt(int32 Step) { return IsOn(Step, 1, 23) ? 2.0f : 0.0f; }
	static bool JabsAt(int32 Step) { return Step % 41 == 30; }
	static bool CancelsAt(int32 Step) { return Step % 67 > 48 && Step % 67 < 53 && !JabsAt(Step); }
	static bool WavesAt(int32 Step) { return IsOn(Step, 4, 19); }
	static float RaiseAt(int32 Step) { return IsOn(Step + 4, 5, 60) ? FMath::Clamp(((Step + 4) % 60 - 5) / 20.0f, 0.0f, 1.0f) : 0.0f; }

	SIMULATE() void Go()
	{
		Steps++;
		Animator->SetFloat(TEXT("Pace"), PaceAt(Steps));
		Animator->SetBool(TEXT("Jabs"), JabsAt(Steps));
		Animator->SetBool(TEXT("Cancels"), CancelsAt(Steps));
		Animator->SetBool(TEXT("Waves"), WavesAt(Steps));
		Animator->SetFloat(TEXT("Raise"), RaiseAt(Steps));
	}

	SIMULATE() void Look()
	{
		Reach.Add(Animator->GetCurveValue(TEXT("Reach")));
		Fist.Add(Animator->GetCurveValue(TEXT("Fist")));
		Lean.Add(Animator->GetCurveValue(TEXT("Lean")));
		Grip.Add(Animator->GetCurveValue(TEXT("Grip")));
		Twist.Add(Animator->GetCurveValue(TEXT("Twist")));
	}

	ON(SlashBegin) void Slashes(const FSlashBegin& Its) { Heard.Add(FString::Printf(TEXT("%d Slash begins with %.1f"), Steps, Its.Power)); }
	ON(SlashEnd) void Slashed() { Heard.Add(FString::Printf(TEXT("%d Slash ends"), Steps)); }
	ON(FlickBegin) void Flicks(const FFlickBegin& Its) { Heard.Add(FString::Printf(TEXT("%d Flick begins with %.1f"), Steps, Its.Power)); }
	ON(FlickEnd) void Flicked() { Heard.Add(FString::Printf(TEXT("%d Flick ends"), Steps)); }
	ON(WhirlBegin) void Whirls(const FWhirlBegin& Its) { Heard.Add(FString::Printf(TEXT("%d Whirl begins with %.1f"), Steps, Its.Power)); }
	ON(WhirlEnd) void Whirled() { Heard.Add(FString::Printf(TEXT("%d Whirl ends"), Steps)); }
	ON(HumBegin) void Hums(const FHumBegin& Its) { Heard.Add(FString::Printf(TEXT("%d Hum begins with %.1f"), Steps, Its.Power)); }
	ON(HumEnd) void Hummed() { Heard.Add(FString::Printf(TEXT("%d Hum ends"), Steps)); }
	ON(Jabbed) void Jabs() { Went.Add(FString::Printf(TEXT("%d Jabbed"), Steps)); }
	ON(StoodUp) void StandsUp() { Went.Add(FString::Printf(TEXT("%d StoodUp"), Steps)); }
};

USTRUCT(BlueprintType)
struct FStab : public FMatchEvent
{
	GENERATED_BODY()
};

/** Hears a Notify State by its name alone. */
UCLASS()
class AStabber : public ASimulatedActor
{
	GENERATED_BODY()

public:
	AStabber();

	UPROPERTY(VisibleAnywhere, Category = "Stabber")
	TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, Category = "Stabber")
	TObjectPtr<UPurrAnimatorComponent> Animator;
	UPROPERTY() int32 Stabs = 0;

	ON(Stab) void Stabbed() { Stabs++; }
};
