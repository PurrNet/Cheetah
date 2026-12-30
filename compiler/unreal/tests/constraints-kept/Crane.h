#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "TimerManager.h"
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
	UPROPERTY() TObjectPtr<ACargo> Bare; // It has no body
	// 1 is a weld and 2 a hinge. 3's crate is destroyed, which nothing is said of, and then it's given Bare, which is
	// said. 4 is tied and kept in the very tick the level opens, and 5 tied in it and not kept. 6's hook is destroyed,
	// and nullptr in its place is the world. 7's timer lets go in the very tick that ties it
	UPROPERTY() int32 Which = 0;
	UPROPERTY() FTimerHandle Due;
	SIMULATE() void Work();
	void LetGo();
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
