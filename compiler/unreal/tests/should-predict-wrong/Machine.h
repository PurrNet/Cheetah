#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Machine.generated.h"

// What this machine alone has isn't the player's whose machine asks
UCLASS()
class AMachine : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Count = 0;
	float Shown = 0;

	SHOULD_PREDICT() bool Unmarked(FPlayerID Player) const { return Shown > 0; }
	SHOULD_PREDICT() bool Through(FPlayerID Player) const { return IsShown(); }
	SHOULD_PREDICT() bool Mine(FPlayerID Player) const { return IsOwner(); }
	SHOULD_PREDICT() bool Server(FPlayerID Who) const { return HasAuthority(); }
	SHOULD_PREDICT() bool Frame(FPlayerID Player) const { return GetWorld()->GetDeltaSeconds() > 0.1f; }

	bool IsShown() const { return Shown > 0; }
};
