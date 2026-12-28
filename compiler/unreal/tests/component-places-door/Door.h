#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "Simulated.h"
#include "Door.generated.h"

// In a match with bodies where nothing is given another scale, what a hinge carries goes by the one its Actor has
UCLASS()
class ADoor : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Hinge;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Panel;
	UPROPERTY() float Open = 0;
	SIMULATE() void Step()
	{
		Open = FMath::FInterpConstantTo(Open, 90.0f, Match::DeltaTime(), 45.0f);
		Hinge->SetRelativeRotation(FRotator(0, Open, 0));
		Panel->SetCollisionEnabled(Open < 90 ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	}
};
