#pragma once

#include "Engine/DataTable.h"
#include "Kismet/DataTableFunctionLibrary.h"
#include "Simulated.h"
#include "Wrong.generated.h"

class UTexture2D;

USTRUCT(BlueprintType)
struct FGemRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) int32 Worth = 1;
	UPROPERTY(EditAnywhere) TMap<FName, int32> Prices;
	UPROPERTY(EditAnywhere) TObjectPtr<UTexture2D> Icon;
};

USTRUCT()
struct FPurse
{
	GENERATED_BODY()

	UPROPERTY() int32 Gold = 0;
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TObjectPtr<UDataTable> Gems;
	UPROPERTY(EditAnywhere) FDataTableRowHandle Best;
	UPROPERTY() bool bSaid = false;

	SIMULATE()
	void Rows()
	{
		const FPurse* Purse = Gems->FindRow<FPurse>(TEXT("Ruby"), TEXT("Rows"));
		const FGemRow* Ruby = Gems->FindRow<FGemRow>(TEXT("Ruby"), TEXT("Rows"));
		const FGemRow* Said = Gems->FindRow<FGemRow>(TEXT("Ruby"), TEXT("Rows"), bSaid);
		const FGemRow Whole = *Ruby;
		if (Ruby->Icon) bSaid = true;
		Gems->FindRow<FGemRow>(TEXT("Ruby"), TEXT("Rows"))->Worth = 3;
		for (const TPair<FName, uint8*>& Each : Gems->GetRowMap()) bSaid = true;
		const FPurse* Held = Best.GetRow<FPurse>(TEXT("Rows"));
	}

	SIMULATE()
	void Changes()
	{
		Gems->AddRow(TEXT("Opal"), FGemRow());
		Gems->EmptyTable();
		TArray<FString> Column = UDataTableFunctionLibrary::GetDataTableColumnAsString(Gems, TEXT("Worth"));
	}
};
