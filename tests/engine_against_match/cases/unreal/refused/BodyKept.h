#pragma once

#include "CoreMinimal.h"
#include "Shapes.h"
#include "BodyKept.generated.h"

// Chooses whose body to push, and keeps it in a local
UCLASS()
class ABodyKept : public ACrate
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<ACrate> Other;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Go()
	{
		Ticks++;
		UPurrBodyComponent* Which = Other ? Other->Body : Body;
		if (Ticks == 5) Which->AddImpulse(FVector(0, 0, 5000));
	}
};
