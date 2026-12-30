#pragma once

#include "CoreMinimal.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Tollgate.generated.h"

/** Solid, so a Dynamic NavMesh has a hole where it is, for as long as it stops those who walk. */
UCLASS()
class ATollgate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ATollgate();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Steps = 0;

	SIMULATE() void Work();

private:
	void Ask(const TCHAR* What) const;
};
