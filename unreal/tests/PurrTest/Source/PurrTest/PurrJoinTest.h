#pragma once

#include "MatchAuthenticator.h"
#include "PurrMatch.h"
#include "PurrJoinTest.generated.h"

/** Lets in who says "sesame". Both halves answer some frames after they're asked, as a request over the network would. */
UCLASS()
class UWordAuthenticator : public UMatchAuthenticator
{
	GENERATED_BODY()

public:
	virtual void GetClientPayload_Implementation() override;
	virtual void ValidateClientPayload_Implementation(const FString& Payload, FJoiningPlayer Player) override;

	static FString Word;   // What this machine's player says. Empty: it has nothing to say
	static int32 Let, Not; // Checked so far
};

/** Plays the match until Done says so. False once Seconds of the clock are over. */
bool Until(UPurrMatch* Match, double Seconds, TFunctionRef<bool()> Done);

/** Hears why a match ended. */
UCLASS()
class UPurrListener : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION()
	void Hear(EPurrDisconnectReason Reason, const FString& Message);

	TArray<TPair<EPurrDisconnectReason, FString>> Heard;
};
