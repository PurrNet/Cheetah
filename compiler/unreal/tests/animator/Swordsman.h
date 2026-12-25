#pragma once

#include "CoreMinimal.h"
#include "PurrAnimator.h"
#include "Simulated.h"
#include "Swordsman.generated.h"

/** The walk's Footstep notify, which the match hears too: its event has the notify's name after the F. */
USTRUCT(BlueprintType)
struct FFootstep : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() FString Foot;
	UPROPERTY() float Loudness = 1;
};

namespace Params
{
	static const FName Guard = TEXT("Guard");
}

UCLASS()
class ASwordsman : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ASwordsman();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrAnimatorComponent> Animator;
	UPROPERTY() int32 Combo = 1;
	UPROPERTY() int32 Steps = 0;
	static inline const FName Speed = TEXT("Speed");

	SIMULATE() void Drive();
	SIMULATE() void Watch();
	ON(Footstep) void Stepped(const FFootstep& Step);
	COMMAND(WithOwnership) void Taunt() { Animator->CrossFade(TEXT("Taunt"), 0.25f); }
	bool Busy() const
	{
		const FAnimatorStateInfo State = Animator->GetCurrentAnimatorStateInfo(0);
		return Animator->IsInTransition() || State.IsName(TEXT("Swing1"));
	}
};

/** What the fighter throws from its hand. */
UCLASS()
class AKnife : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ON(Spawned) void Thrown() { UE_LOG(LogTemp, Display, TEXT("thrown from %s"), *GetActorLocation().ToString()); }
};

/** Looks at the fighter, and freezes it once. */
UCLASS()
class AOnlooker : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<ASwordsman> Held;

	SIMULATE() void Guard();
};
