#pragma once

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CoreMinimal.h"
#include "NavAreas/NavArea_Null.h"
#include "NavModifierComponent.h"
#include "NavModifierVolume.h"
#include "Simulated.h"
#include "Barricade.generated.h"

UCLASS()
class UGooComponent : public UNavModifierComponent
{
	GENERATED_BODY()
};

USTRUCT()
struct FKeptModifier
{
	GENERATED_BODY()
	UPROPERTY() UNavModifierComponent* Which = nullptr;
};

UCLASS()
class ABarricade : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() UBoxComponent* Box;
	UPROPERTY() UStaticMeshComponent* Mesh;
	UPROPERTY() UPrimitiveComponent* Any;
	UPROPERTY() UNavModifierComponent* Modifier;
	UPROPERTY() UNavModifierComponent* Other;
	UPROPERTY() TObjectPtr<ANavModifierVolume> Volume;
	UPROPERTY() TSubclassOf<UNavArea> Area;
	UPROPERTY() int32 Count = 0;

	COMMAND(WithOwnership) void Send(UNavModifierComponent* Which);
	ON_CHANGED(Modifier) void Changed();
	SIMULATE() void Shapes();
	SIMULATE() void Modifiers();
	SIMULATE() void Areas();
	SIMULATE() void Code();
};
