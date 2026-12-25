#pragma once

#include "CoreMinimal.h"
#include "Components/CapsuleComponent.h"
#include "PurrAnimator.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Stroller.generated.h"

/** A body that code moves: its walk is the animation's, as far as nothing is in its way. */
UCLASS()
class AStroller : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrAnimatorComponent> Animator;

	SIMULATE() void Walk() { Animator->SetFloat(TEXT("Speed"), Match::Tick() < 60 ? 200 : 0); }
	SIMULATE(After = Stages::Animation) void Aim();
	SIMULATE(Before = Stages::Animation) void Early() { Seen = Animator->GetCurrentAnimatorStateInfo().NormalizedTime; }
	UPROPERTY() float Seen = 0;
};

/** One that walks into a wall, and through it once no query meets its capsule. */
UCLASS()
class ASpecter : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Capsule;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrAnimatorComponent> Animator;

	SIMULATE(After = ARoller::Walk) void Haunt();
};

/** A body that falls and is pushed: its walk is a speed, and its fall its own. */
UCLASS()
class ARoller : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrAnimatorComponent> Animator;

	SIMULATE(After = AStroller::Walk) void Walk();
	SIMULATE(After = Stages::Physics) void Look();
};
