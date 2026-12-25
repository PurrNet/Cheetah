#pragma once

#include "CoreMinimal.h"
#include "PurrAnimator.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Shown.generated.h"

USTRUCT()
struct FPoked : public FMatchEvent
{
	GENERATED_BODY()
};

// What this machine runs reads an animator and a body, and changes neither
UCLASS()
class AShown : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrAnimatorComponent> Animator;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() TObjectPtr<AShown> Other;
	float Fast = 0;

	SIMULATE() void Step() { Animator->SetFloat(TEXT("Speed"), 1); Send(FPoked{}); }
	ON(Poked, Local) UFUNCTION() void Heard(const FPoked& Poke) { Other->Animator->SetTrigger(TEXT("Wave")); }
	virtual void Tick(float Seconds) override
	{
		Animator->SetFloat(TEXT("Speed"), 1);
		Body->AddImpulse(FVector(1, 0, 0));
		Fast = Animator->GetFloat(TEXT("Speed")) + Body->GetMass();
	}
	virtual void BeginPlay() override { Animator->Play(TEXT("Idle")); }
};
