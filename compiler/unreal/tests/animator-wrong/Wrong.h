#pragma once

#include "CoreMinimal.h"
#include "PurrAnimator.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Wrong.generated.h"

// Each line is wrong once
UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrAnimatorComponent> Animator;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() TArray<TObjectPtr<UPurrAnimatorComponent>> All;
	UPROPERTY() int32 Swing = 0;
	static const FName Later;

	SIMULATE() void Step()
	{
		Animator->SetFloat(TEXT("Speed"));
		Animator->SetFlot(TEXT("Speed"), 1);
		Animator->SetFloat(3, 1);
		Animator->SetFloat(Later, 1);
		Animator->SetBool(TEXT(""), true);
		Animator->PlayAnimMontage(Swing);
		Animator->GetAnimInstance();
		Animator->SetVector(TEXT("Way"), FVector(1, 0, 0));
		Animator->SetFloat(TEXT("Speed"), TEXT("fast"));
		Animator = nullptr;
		if (Animator->GetFloat(TEXT("Speed")) == TEXT("fast")) Swing++;
	}
	ON_CHANGED(Animator) void Turned() { Swing++; }
};
