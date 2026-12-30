#pragma once

#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CoreMinimal.h"
#include "NavModifierComponent.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Barrier.generated.h"

/** A modifier of the project's own is a Nav Modifier too. */
UCLASS()
class UTarComponent : public UNavModifierComponent
{
	GENERATED_BODY()
public:
	UTarComponent();
};

/** Ground that's dear or closed, where it lies. */
UCLASS()
class ATarPit : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ATarPit();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UTarComponent> Tar;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Pool;
};

/** Closes the one way between two places, each time another way, and says what paths make of it. */
UCLASS()
class ABarrier : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ABarrier();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Leaf;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Slab;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) TObjectPtr<ATarPit> Pit;
	UPROPERTY(EditAnywhere) TArray<TSubclassOf<UNavArea>> Kinds;
	UPROPERTY() int32 Steps = 0;

	SIMULATE() void Work();

private:
	void Ask(const TCHAR* What, bool bLarge = false) const;
	void Close(bool bShut);
	void Soak();
	void Lift();
};
