#pragma once
#include "Simulated.h"
#include "Twins.generated.h"

// Two .cpp files with a function and a constant of one name each, of their own (Unreal compiles them apart: bUseUnity = false)
inline constexpr int32 Most = 1;

UCLASS()
class ATwins : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Sum = Most;
	UPROPERTY() int32 Firsts = 0;
	SIMULATE() void First();
	SIMULATE() void Second();
};
