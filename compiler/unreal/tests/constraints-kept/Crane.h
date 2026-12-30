#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Crane.generated.h"

UCLASS()
class ACargo : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ACargo();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Box;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
};

// Its constraint holds a crate under its hook, and goes on into the next level with the three of them (Match::Keep)
UCLASS()
class ACrane : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ACrane();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPhysicsConstraintComponent> Hold;
	UPROPERTY() TObjectPtr<ACargo> Hook;
	UPROPERTY() TObjectPtr<ACargo> Crate;
	UPROPERTY() int32 Which = 0; // 1 a weld, 2 a hinge, 3 a weld whose crate is destroyed, which nothing is said of
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Work();
};

// Opens the next level
UCLASS()
class ADoor : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE() void Wait() { if (Match::Tick() == 30) UGameplayStatics::OpenLevel(this, TEXT("/Engine/Maps/Entry")); }
	ON(Destroyed) void Gone() { UE_LOG(LogTemp, Display, TEXT("the first level goes at %d"), Match::Tick()); }
};
