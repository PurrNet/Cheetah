#pragma once

#include "CoreMinimal.h"
#include "Kismet/GameplayStatics.h"
#include "Simulated.h"
#include "PurrAgain.generated.h"

/** Opens the level it's in again when it's told to, and names no other (PurrSessionTest.cpp). */
UCLASS()
class AAgain : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Turns = 0;

	SIMULATE() void Turn();
	COMMAND(WithSender) void Restart(FPlayerID Sender);
};

/** This machine's own: what it does to the match from a key, and as its level begins. */
UCLASS()
class AStopper : public AActor
{
	GENERATED_BODY()
public:
	COMMAND(Dev, Local) UFUNCTION() static void StopNow(bool bAgain);
	virtual void BeginPlay() override;
};
