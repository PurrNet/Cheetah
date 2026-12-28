#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrAgain.generated.h"

/** This machine's own: what it does to the match from a key, and as its level begins. */
UCLASS()
class AStopper : public AActor
{
	GENERATED_BODY()
public:
	COMMAND(Dev, Local) UFUNCTION() static void StopNow(bool bAgain);
	virtual void BeginPlay() override;
};
