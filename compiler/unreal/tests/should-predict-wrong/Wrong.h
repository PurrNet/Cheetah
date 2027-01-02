#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

// What a SHOULD_PREDICT method is declared as
UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FPlayerID Target;
	UPROPERTY() int32 Count = 0;

	SHOULD_PREDICT() int32 Number(FPlayerID Player) const { return Count; }
	SHOULD_PREDICT() void Nothing(FPlayerID Player) const {}
	SHOULD_PREDICT() FMatchTask Later(FPlayerID Player) { co_await Match::NextTick(); Count++; }
	SHOULD_PREDICT() bool NoPlayer() const { return Count > 3; }
	SHOULD_PREDICT() bool TwoPlayers(FPlayerID Player, FPlayerID Other) const { return Player == Other; }
	SHOULD_PREDICT() bool More(FPlayerID Player, int32 Least) const { return Count > Least; }
	SHOULD_PREDICT() bool Frame(float DeltaTime, FPlayerID Player) const { return DeltaTime > 0; }
	SHOULD_PREDICT() bool Controller(APlayerController* Player) const { return Player != nullptr; }
	SHOULD_PREDICT() bool Changed(FPlayerID& Player) const { return Target == Player; }
	SHOULD_PREDICT() static bool Shared(FPlayerID Player) { return true; }
	SHOULD_PREDICT() bool Waits(FPlayerID Player) { co_await Match::NextTick(); return true; }
};
