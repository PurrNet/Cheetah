#pragma once

// A simulated Actor beside a packet (UPurrMatch::SendPacket): its struct and what this machine does with it are none of
// the match's, whatever the struct holds

#include "CoreMinimal.h"
#include "PurrMatch.h"
#include "Simulated.h"
#include "Voice.generated.h"

USTRUCT(BlueprintType)
struct FVoiceFrame : public FMatchPacket
{
	GENERATED_BODY()

	UPROPERTY() uint16 Sequence = 0;
	UPROPERTY() TArray<uint8> Data;
	UPROPERTY() TMap<FName, FString> Words;
	UPROPERTY() TOptional<FVector> From;
};

UCLASS()
class ASpeaker : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Said = 0;

	SIMULATE() void Count();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	void Heard(FPlayerID Sender, const FVoiceFrame& Frame);

private:
	uint16 Next = 0;
	TArray<uint8> Sound;
};
