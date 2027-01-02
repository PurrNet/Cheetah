#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "PurrAnimator.h"
#include "Simulated.h"
#include "PurrAnimatorTest.generated.h"

/** The strike's Struck notify, which the match hears. */
USTRUCT(BlueprintType)
struct FStruck : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() float Force = 2;
};

/** The strike's Ended State Event. */
USTRUCT(BlueprintType)
struct FRested : public FMatchEvent
{
	GENERATED_BODY()
};

/** Runs, strikes and raises an arm at ticks the test has Unreal's own animation do the same at. */
UCLASS()
class AFencer : public ASimulatedActor
{
	GENERATED_BODY()

public:
	AFencer();

	UPROPERTY(VisibleAnywhere, Category = "Fencer")
	TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, Category = "Fencer")
	TObjectPtr<UPurrAnimatorComponent> Animator;

	UPROPERTY() int32 Steps = 0;
	UPROPERTY() int32 Strikes = 0;
	UPROPERTY() int32 StruckAt = 0;
	UPROPERTY() float Force = 0;
	UPROPERTY() int32 Rests = 0;
	UPROPERTY() FString Bone;
	UPROPERTY() FString Playing;
	UPROPERTY() TArray<FString> States;
	UPROPERTY() TArray<FVector> Hands;
	UPROPERTY() TArray<FVector> Heads;
	UPROPERTY() TArray<FVector> Feet;

	static float SpeedAt(int32 Step) { return Step >= 30 && Step < 120 ? 300.0f : Step >= 200 && Step < 260 ? 120.0f : 0.0f; }
	static bool StrikesAt(int32 Step) { return Step == 150 || Step == 230; }
	static float RaiseAt(int32 Step) { return FMath::Clamp((Step - 60) / 60.0f, 0.0f, 1.0f); }

	SIMULATE() void Fence()
	{
		Steps++;
		Animator->SetFloat(TEXT("Speed"), SpeedAt(Steps));
		Animator->SetFloat(TEXT("Raise"), RaiseAt(Steps));
		if (StrikesAt(Steps))
		{
			Animator->SetTrigger(TEXT("Strike"));
		}
	}

	SIMULATE() void Watch()
	{
		Hands.Add(Animator->GetSocketLocation(TEXT("hand_r")));
		Heads.Add(Animator->GetSocketLocation(TEXT("head")));
		Feet.Add(Animator->GetBoneLocation(TEXT("foot_l")));
		const FString Now = Animator->GetCurrentStateName();
		if (Now != Playing)
		{
			Playing = Now;
			States.Add(Now);
		}
		if (Steps == 100)
		{
			FHitResult Hit;
			const FVector Head = Animator->GetSocketLocation(TEXT("head"));
			if (Match::LineTrace(Hit, Head + FVector(300, 0, 5), Head + FVector(0, 0, 5)))
			{
				Bone = Hit.BoneName.ToString();
			}
		}
	}

	ON(Struck) void Strike(const FStruck& Its)
	{
		Strikes++;
		StruckAt = Steps;
		Force = Its.Force;
	}

	ON(Rested) void Rest() { Rests++; }
};

/** ...and plays states by code, once the test has looked at all it does by its rules. */
UCLASS()
class AOrderedFencer : public AFencer
{
	GENERATED_BODY()

public:
	static constexpr int32 PlaysAt = 500;

	SIMULATE() void Order()
	{
		if (Steps == PlaysAt)
		{
			Animator->Play(TEXT("Swing"));
		}
		if (Steps == PlaysAt + 4)
		{
			Animator->Play(TEXT("Idle"));
		}
	}
};

/** What no animation of the strider's has a notify for. */
USTRUCT(BlueprintType)
struct FStumbled : public FMatchEvent
{
	GENERATED_BODY()
};

/** Changes its pace, with its states' animations kept in step. */
UCLASS()
class AStrider : public ASimulatedActor
{
	GENERATED_BODY()

public:
	AStrider();

	UPROPERTY(VisibleAnywhere, Category = "Strider")
	TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, Category = "Strider")
	TObjectPtr<UPurrAnimatorComponent> Animator;

	UPROPERTY() int32 Steps = 0;
	UPROPERTY() FString Playing;
	UPROPERTY() TArray<FString> States;
	UPROPERTY() TArray<FVector> Feet;
	UPROPERTY() TArray<FVector> Heads;
	UPROPERTY() int32 Falls = 0;

	ON(Stumbled) void Stumble() { Falls++; }

	static float PaceAt(int32 Step) { return Step < 50 ? 1.0f : Step < 110 ? 2.0f : Step < 170 ? 1.0f : Step < 220 ? 2.0f : 3.0f; }
	static float MixAt(int32 Step) { return FMath::Clamp(320.0f - Step, 0.0f, 100.0f); }

	SIMULATE() void Go()
	{
		Steps++;
		Animator->SetFloat(TEXT("Pace"), PaceAt(Steps));
		Animator->SetFloat(TEXT("Mix"), MixAt(Steps));
	}

	SIMULATE() void Look()
	{
		Feet.Add(Animator->GetSocketLocation(TEXT("foot_l")));
		Heads.Add(Animator->GetSocketLocation(TEXT("head")));
		const FString Now = Animator->GetCurrentStateName();
		if (Now != Playing)
		{
			Playing = Now;
			States.Add(Now);
		}
	}
};

/** Stands, walks and runs by a blend space, and then by one whose animations have no sync markers. */
UCLASS()
class AGaiter : public ASimulatedActor
{
	GENERATED_BODY()

public:
	AGaiter();

	UPROPERTY(VisibleAnywhere, Category = "Gaiter")
	TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, Category = "Gaiter")
	TObjectPtr<UPurrAnimatorComponent> Animator;

	UPROPERTY() int32 Steps = 0;
	UPROPERTY() TArray<FVector> Feet;
	UPROPERTY() TArray<FVector> Heads;

	static float SpeedAt(int32 Step) { return Step < 40 ? 0.0f : Step < 100 ? 16.0f : Step < 150 ? 33.0f : Step < 190 ? 50.0f : Step < 240 ? 67.0f : Step < 290 ? 83.0f : Step < 320 ? 67.0f : 33.0f; }
	static bool LooseAt(int32 Step) { return Step >= 320; }

	SIMULATE() void Go()
	{
		Steps++;
		Animator->SetFloat(TEXT("Speed"), SpeedAt(Steps));
		Animator->SetBool(TEXT("Loose"), LooseAt(Steps));
	}

	SIMULATE() void Look()
	{
		Feet.Add(Animator->GetSocketLocation(TEXT("foot_l")));
		Heads.Add(Animator->GetSocketLocation(TEXT("head")));
	}
};

/** Goes between blended poses before it's at them, and to a state machine a bool fades in. */
UCLASS()
class AWaver : public ASimulatedActor
{
	GENERATED_BODY()

public:
	AWaver();

	UPROPERTY(VisibleAnywhere, Category = "Waver")
	TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, Category = "Waver")
	TObjectPtr<UPurrAnimatorComponent> Animator;

	UPROPERTY() int32 Steps = 0;
	UPROPERTY() TArray<FVector> Feet;
	UPROPERTY() TArray<FVector> Hands;

	static bool WalksAt(int32 Step) { return (Step >= 20 && Step < 60) || (Step >= 66 && Step < 130) || (Step >= 133 && Step < 220); }
	static bool WavesAt(int32 Step) { return (Step >= 40 && Step < 80) || (Step >= 90 && Step < 96) || (Step >= 150 && Step < 280); }
	static float PaceAt(int32 Step) { return (Step >= 70 && Step < 77) || (Step >= 170 && Step < 180) || (Step >= 186 && Step < 240) ? 2.0f : 0.0f; }

	SIMULATE() void Go()
	{
		Steps++;
		Animator->SetBool(TEXT("Walks"), WalksAt(Steps));
		Animator->SetBool(TEXT("Waves"), WavesAt(Steps));
		Animator->SetFloat(TEXT("Pace"), PaceAt(Steps));
	}

	SIMULATE() void Look()
	{
		Feet.Add(Animator->GetSocketLocation(TEXT("foot_l")));
		Hands.Add(Animator->GetSocketLocation(TEXT("hand_r")));
	}
};
