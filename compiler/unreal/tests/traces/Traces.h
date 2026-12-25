// Every trace and overlap there is, along a line of things that answer it differently
#pragma once

#include "Simulated.h"
#include "Traces.generated.h"

class UBoxComponent;
class UPurrBodyComponent;

// What stands on the line, told apart by its number
UCLASS()
class AThing : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() UBoxComponent* Box;
	UPROPERTY() UPurrBodyComponent* Body;
	UPROPERTY() int32 Number = 0;
};

UCLASS()
class ATracer : public ASimulatedActor
{
	GENERATED_BODY()

public:
	SIMULATE() void Think();
	void Lines() const;
	void Shapes();
	void Overlaps();
	void PastSome();
	void Kinds() const;
	static FString Told(const TArray<FHitResult>& Hits);

	UPROPERTY() TArray<AThing*> Kept;
};
