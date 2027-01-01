#pragma once

#include "CoreMinimal.h"
#include "PurrAnimator.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "TimerManager.h"
#include "Order.generated.h"

// A timer changes nothing of where the other methods run: one that changes a body is before the physics step that moves it,
// one that reads a bone after the animators' that puts it there, and the timers after them all
UCLASS()
class ASled : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ASled();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Pushes = 0;
	UPROPERTY() FTimerHandle Looking;

	ON(Spawned) void Start() { GetWorldTimerManager().SetTimer(Looking, this, &ASled::Look, 1.f / 60, true); }
	SIMULATE() void Push()
	{
		if (Match::Tick() != 5) return;
		Body->SetPhysicsLinearVelocity(FVector(600, 0, 0));
		Pushes++;
	}
	void Look()
	{
		if (Match::Tick() >= 4 && Match::Tick() <= 6) UE_LOG(LogTemp, Display, TEXT("the sled: %d pushes, %.0f cm along at %d"), Pushes, GetActorLocation().X, Match::Tick());
	}
};

UCLASS()
class ADancer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ADancer();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrAnimatorComponent> Animator;
	UPROPERTY() float Hand = 0;
	UPROPERTY() FTimerHandle Looking;

	ON(Spawned) void Start() { GetWorldTimerManager().SetTimer(Looking, this, &ADancer::Look, 1.f / 60, true); }
	SIMULATE() void Reach() { Hand = Animator->GetBoneLocation(TEXT("hand_r")).Z; }
	SIMULATE() void Lead() { if (Match::Tick() == 5) Animator->SetBool(TEXT("Go"), true); }
	void Look()
	{
		if (Match::Tick() >= 4 && Match::Tick() <= 6) UE_LOG(LogTemp, Display, TEXT("the dancer: its hand is %.0f cm up at %d"), Hand, Match::Tick());
	}
};
