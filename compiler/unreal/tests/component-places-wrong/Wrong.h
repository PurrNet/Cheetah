#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Simulated.h"
#include "Wrong.generated.h"

USTRUCT()
struct FKept
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<USceneComponent> Where;
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<USceneComponent> Muzzle;
	UPROPERTY() TObjectPtr<UCameraComponent> Eye;
	UPROPERTY() TObjectPtr<UPointLightComponent> Light;
	UPROPERTY() TObjectPtr<UBoxComponent> Box;
	SIMULATE() void Places();
	SIMULATE() void Keeps();
	COMMAND() void Tell(USceneComponent* Which);
	ON_CHANGED(Muzzle) void Moved() {}
};
