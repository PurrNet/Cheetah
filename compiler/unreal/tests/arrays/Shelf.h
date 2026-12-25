#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Shelf.generated.h"

USTRUCT()
struct FShelfRow
{
	GENERATED_BODY()
	UPROPERTY() TArray<int32> Books;
	UPROPERTY() FString Label;
	UPROPERTY() int32 Room = 3;
};

UCLASS()
class AShelf : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Books;
	UPROPERTY() TArray<FString> Names;
	UPROPERTY() TArray<FShelfRow> Rows;
	UPROPERTY() TArray<ASimulatedActor*> Near;
	UPROPERTY() AShelf* Other = nullptr;

	SIMULATE() void Run();

private:
	void Change();
	void Inside();
	void Reach();
	int32 Next();
	UPROPERTY() int32 Asked = 0;
};
