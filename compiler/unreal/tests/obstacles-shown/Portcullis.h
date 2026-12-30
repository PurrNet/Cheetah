#pragma once

#include "Components/BoxComponent.h"
#include "CoreMinimal.h"
#include "NavAreas/NavArea_Null.h"
#include "NavModifierComponent.h"
#include "NavModifierVolume.h"
#include "Simulated.h"
#include "Portcullis.generated.h"

/** Asks for a path, and has this machine change what it's found over. */
UCLASS()
class APortcullis : public ASimulatedActor
{
	GENERATED_BODY()
public:
	APortcullis();
	UPROPERTY() UBoxComponent* Bars;
	UPROPERTY() UBoxComponent* Unnamed;
	UPROPERTY() UNavModifierComponent* Mud;
	UPROPERTY() UNavModifierComponent* Sand;
	UPROPERTY() TObjectPtr<ANavModifierVolume> Volume;
	UPROPERTY() bool bWay = false;

	SIMULATE() void Work();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void OnConstruction(const FTransform& Transform) override;

private:
	void Shut(bool bShut);
};
