#pragma once

#include "Commandlets/Commandlet.h"
#include "AgainstCommandlet.generated.h"

/** Plays the scenes asked for and writes what came of each: -run=Against -Out=<file> [-Only=bodies/falls/ball,life/timer] */
UCLASS()
class UAgainstCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UAgainstCommandlet() { UseCommandletResultAsExitCode = true; } // The match says as errors what a scene may well be there for
	virtual int32 Main(const FString& Params) override;
};
