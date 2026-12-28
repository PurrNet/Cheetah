#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "HingedGate.generated.h"

// A panel on a hinge, which the code turns: what the panel meets goes with it, and so does the bell on its end
UCLASS()
class AHingedGate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AHingedGate();
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Hinge;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Panel; // Which no code names
	UPROPERTY(VisibleAnywhere) TObjectPtr<UArrowComponent> Bell;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Step();
	double Top(double X, double Y) const;
	void Say(const TCHAR* When);
	UPROPERTY() FVector Tops = FVector::ZeroVector; // As it last said them
	UPROPERTY() FVector Rang = FVector::ZeroVector;
	UPROPERTY() double OnPanel = 0; // Its top halfway from the hinge to the bell, wherever that is
	FVector BellAt() const { return Bell->GetComponentLocation(); }
};

// Asks another for its component's place, and has its own by every way of saying one
UCLASS()
class APlacer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	APlacer();
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Mount;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Eye;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<USceneComponent>> Muzzles;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> None;
	UPROPERTY() TObjectPtr<AHingedGate> Gate;
	UPROPERTY(EditAnywhere) TSubclassOf<AHingedGate> Makes;
	UPROPERTY() TObjectPtr<AHingedGate> Made;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Step();
	void Told(USceneComponent* One, const TCHAR* What) const;
};
