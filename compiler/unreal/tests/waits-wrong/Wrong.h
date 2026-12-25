#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Hp = 10;
	UPROPERTY() FMatchTask Kept;
	UPROPERTY() TObjectPtr<AWrong> Other;

	SIMULATE() FMatchTask Step();
	SIMULATE() void Uses();
	COMMAND(WithOwnership) FMatchTask Ask();
	void Waits();
	FMatchTask Never();
	FMatchTask Takes(int32& Number);
	FMatchTask Fine();
	FMatchTask Reads();
	void Tick(float DeltaSeconds);
};
