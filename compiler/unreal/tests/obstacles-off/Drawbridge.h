#pragma once

#include "CoreMinimal.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Drawbridge.generated.h"

/** Solid, so a Dynamic NavMesh has a hole where it is, until its collision is turned off. */
UCLASS()
class ADrawbridge : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ADrawbridge();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Steps = 0;

	SIMULATE() void Work();

private:
	void Ask(const TCHAR* What) const;
};
