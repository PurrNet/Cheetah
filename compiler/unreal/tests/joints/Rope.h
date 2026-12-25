#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Rope.generated.h"

// Hung from a Physics Constraint that breaks: from the level's own collision, or from another of these
UCLASS()
class AHung : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FString Named;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Broke = 0;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() float Pull = 0;

	SIMULATE() void Pulled()
	{
		Ticks++;
		if (Ticks == 20) Body->AddImpulse(FVector(0, 0, -Pull), true);
		if (Ticks == 40) UE_LOG(LogTemp, Display, TEXT("%s broke %d"), *Named, Broke);
	}

	ON(ConstraintBroken) void Snapped(const FConstraintBroken& Broken)
	{
		Broke++;
		const AHung* From = Cast<AHung>(Broken.Other);
		UE_LOG(LogTemp, Display, TEXT("%s let go of %s, which held it %s, and turned it %d"), *Named, From ? *From->Named : TEXT("the level"), Broken.Force.Z > 0 ? TEXT("up") : TEXT("down"),
			Broken.Torque.Size() > 1000000);
	}
};
