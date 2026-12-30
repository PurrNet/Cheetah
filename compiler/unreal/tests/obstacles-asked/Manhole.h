#pragma once

#include "Components/BoxComponent.h"
#include "CoreMinimal.h"
#include "NavAreas/NavArea_Null.h"
#include "Simulated.h"
#include "Manhole.generated.h"

/** What its constructor sets cuts the ground, wherever its code moves it: the code itself says nothing of that. */
UCLASS()
class AManhole : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AManhole();
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Hinge;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Cover;
	UPROPERTY() int32 Steps = 0;

	SIMULATE() void Work();

private:
	void Ask(const TCHAR* What) const;
};
