#pragma once

#include "CoreMinimal.h"
#include "PurrAnimator.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Order.generated.h"

// Where a method runs against the physics step and the animators', whatever After = Stages::Tick says of the others:
// one that changes a body runs before the step that moves it, last of those that do
UCLASS()
class ASled : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ASled();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Pushes = 0;

	SIMULATE(After = Stages::Physics) void Look()
	{
		if (Match::Tick() == 4 || Match::Tick() == 5) UE_LOG(LogTemp, Display, TEXT("%d pushes, %.0f cm along at %d"), Pushes, GetActorLocation().X, Match::Tick());
	}
	SIMULATE(After = Stages::Tick) void Push()
	{
		if (Match::Tick() == 5) Body->SetPhysicsLinearVelocity(FVector(600, 0, 0));
		if (Match::Tick() == 5) UE_LOG(LogTemp, Display, TEXT("pushed after %d"), Pushes);
	}
	SIMULATE() void Count() { if (Match::Tick() == 5) Pushes++; }
};

// One that reads what an animator plays runs after it, though the one that tells it what to play is after every other
UCLASS()
class ADancer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ADancer();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrAnimatorComponent> Animator;

	SIMULATE() void Watch()
	{
		const bool bWalks = Animator->GetCurrentAnimatorStateInfo().IsName(TEXT("Walk"));
		if (Match::Tick() == 4 || Match::Tick() == 5) UE_LOG(LogTemp, Display, TEXT("the dancer %s at %d"), bWalks ? TEXT("walks") : TEXT("stands"), Match::Tick());
	}
	SIMULATE(After = Stages::Tick) void Lead() { if (Match::Tick() == 5) Animator->SetBool(TEXT("Go"), true); }
};
