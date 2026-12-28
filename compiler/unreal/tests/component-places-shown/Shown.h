#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraComponent.h"
#include "Components/PointLightComponent.h"
#include "Simulated.h"
#include "Shown.generated.h"

// What this machine moves of a component whose place the match asks for is seen elsewhere than the match has it. One no
// simulated code names is this machine's alone
UCLASS()
class ALamp : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) USceneComponent* Muzzle;
	UPROPERTY(VisibleAnywhere) UCameraComponent* Eye;
	UPROPERTY(VisibleAnywhere) UPointLightComponent* Bulb;
	UPROPERTY() FVector At;
	SIMULATE() void Step() { At = Muzzle->GetComponentLocation(); }
	void Dim() { Bulb->SetIntensity(5); }
	virtual void Tick(float DeltaTime) override
	{
		Dim();
		Eye->SetRelativeRotation(FRotator(0, 0, 5));
		Bulb->SetRelativeLocation(Muzzle->GetComponentLocation());
		Muzzle->SetVisibility(true);
		Muzzle->AddRelativeLocation(FVector(0, 0, 5));
	}
};
