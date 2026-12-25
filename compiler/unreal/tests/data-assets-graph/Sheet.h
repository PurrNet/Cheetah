// What a Blueprint graph writes of data assets that C++ has no line for: one set on a pin, named as the editor names its row
#pragma once

#include "Engine/DataAsset.h"
#include "Simulated.h"
#include "Sheet.generated.h"

UCLASS()
class USheetItem : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Price = 10;
};

UCLASS()
class USheetTool : public USheetItem
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Uses = 1;
};

UCLASS()
class ASheet : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TObjectPtr<USheetItem> Item;

	SIMULATE() void Think()
	{
		if (Match::Tick() != 1) return;
		if (Item == PurrAsset<USheetItem>(TEXT("Lamp_0badcafe"))) UE_LOG(LogTemp, Display, TEXT("a lamp of %d"), Item->Price);
		Item = PurrAsset<USheetTool>(TEXT("Saw_12345678"));
		const USheetTool* Tool = PurrAsset<USheetTool>(TEXT("Saw_12345678"));
		UE_LOG(LogTemp, Display, TEXT("%s, used %d of %d"), *GetNameSafe(Item), Tool->Uses, PurrAsset<USheetItem>(TEXT("Lamp_0badcafe"))->Price);
	}
};
