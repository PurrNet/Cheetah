#pragma once

#include "CoreMinimal.h"
#include "NavAreas/NavArea_Null.h"
#include "Simulated.h"
#include "Parcel.generated.h"

/** Set down in the way by its own code, where a runner finds another. */
UCLASS()
class AParcel : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FMatchNavObstacle Shape;
	UPROPERTY(EditAnywhere) TSubclassOf<UNavArea> Wet = UNavArea_Null::StaticClass();
	UPROPERTY() TObjectPtr<AParcel> Next;
	UPROPERTY() int32 Steps = 0;
	UPROPERTY() FMatchNavMesh Lid;

	ON(Spawned) void Lie();
	SIMULATE() void Work();

private:
	void Ask(const TCHAR* What) const;
};
