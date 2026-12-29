#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Cells.generated.h"

// IntPoint rounds to the nearest, a half up, as Unreal's does
UCLASS()
class ACells : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE() void Say()
	{
		if (Match::Tick() != 1) return;
		const FIntPoint A = FVector2D(0.6, -0.8).IntPoint(), B = FVector2D(2.5, 1.99).IntPoint(), C = FVector2D(-2.5, -0.4).IntPoint();
		UE_LOG(LogTemp, Display, TEXT("%d %d, %d %d, %d %d"), A.X, A.Y, B.X, B.Y, C.X, C.Y);
	}
};
