#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

USTRUCT()
struct FBook
{
	GENERATED_BODY()
	UPROPERTY() FString Name;
	UPROPERTY() int32 Pages = 0;
};

UCLASS()
class AWrongList : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<FBook> Books;
	UPROPERTY() TArray<int32> Pages;
	UPROPERTY() TArray<TObjectPtr<AWrongList>> Others;
	UPROPERTY() int32 Most = 0;
	SIMULATE() void Run();
	bool IsLong(const FBook& Book) const { return Book.Pages > Most; }
};
