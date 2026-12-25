#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class AWrongShelf : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Books;
	UPROPERTY() TArray<FString> Names;
	SIMULATE() void Run();
};
