#pragma once
#include "Simulated.h"
#include "Wrong.generated.h"

USTRUCT() struct FSpot { GENERATED_BODY() UPROPERTY() int32 X = 0; };

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TMap<FString, int32> Scores;
	UPROPERTY() TMap<float, int32> Near;
	UPROPERTY() TMap<FSpot, int32> Spots;
	UPROPERTY() TSet<FVector> Places;
	UPROPERTY() TMap<FString, UStaticMesh*> Meshes;
	UPROPERTY() TArray<int32> Numbers;
	UPROPERTY() TSet<int32> Seen;
	UPROPERTY() int32* Kept = nullptr;
	SIMULATE() void Run();
};
