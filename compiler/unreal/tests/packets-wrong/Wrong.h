#pragma once

#include "CoreMinimal.h"
#include "PurrMatch.h"
#include "Simulated.h"
#include "Wrong.generated.h"

USTRUCT(BlueprintType)
struct FPing : public FMatchPacket
{
	GENERATED_BODY()

	UPROPERTY() int32 Number = 0;
};

UCLASS()
class AShouter : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Said = 0;

	SIMULATE() void Shout();
	SIMULATE() void Whisper();
	SIMULATE() void Says();

private:
	UPurrMatch* Match = nullptr;
};
