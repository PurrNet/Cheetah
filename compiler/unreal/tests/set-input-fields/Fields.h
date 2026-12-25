#pragma once
#include "Simulated.h"

USTRUCT() struct FNamed { GENERATED_BODY()  UPROPERTY() FString Text; };

USTRUCT()
struct FAim : public FMatchInput
{
	GENERATED_BODY()
	UPROPERTY() FNamed Name;
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE() void Reads(const FAim& In) { }
};
