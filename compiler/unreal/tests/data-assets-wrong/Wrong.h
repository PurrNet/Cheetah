#pragma once

#include "Engine/DataAsset.h"
#include "Simulated.h"
#include "Wrong.generated.h"

class UTexture2D;
class AHolder;

USTRUCT(BlueprintType)
struct FSlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) int32 Count = 0;
};

UCLASS(BlueprintType)
class UThing : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Price = 10;
	UPROPERTY(EditAnywhere) TObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditAnywhere) TMap<FString, int32> Costs;
	UPROPERTY(EditAnywhere) TSet<int32> Marks;
	UPROPERTY(EditAnywhere) FText Row;
	UPROPERTY(EditAnywhere) int32 Curve[3];
	UPROPERTY(EditAnywhere) TArray<FSlot> Slots;
	UPROPERTY() AHolder* Last = nullptr;
	int32 Sold = 0;

	void Sell() { Sold++; }
	void Reprice(int32 To) { Price = To; }
	int32 Cost() const { return Price; }
};

UCLASS(BlueprintType)
class UTool : public UThing
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) float Reach = 1;
};

UCLASS(BlueprintType)
class UFood : public UThing
{
	GENERATED_BODY()
};

UCLASS()
class AHolder : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TObjectPtr<UThing> Thing;
	UPROPERTY(EditAnywhere) TObjectPtr<UFood> Food;
	UPROPERTY(EditAnywhere) TSoftObjectPtr<UTool> Soft;

	SIMULATE() void Think()
	{
		Thing->Price = 5;
		Thing->Slots[0].Count++;
		Thing->Slots.Add(FSlot());
		for (FSlot& Slot : Thing->Slots) Slot.Count = 1;
		FSlot& First = Thing->Slots[0];
		First.Count = 2;
		Thing->Reprice(3);
		Thing->Sell();
		const int32 Cost = Thing->Costs[TEXT("wood")];
		const bool bMarked = Thing->Marks.Contains(3);
		if (Thing->Icon) return;
		if (Thing->Row == TEXT("a")) return;
		const int32 At = Thing->Curve[0];
		if (Thing->Last) return;
		UTool* Tool = Thing;
		UTool* Never = Cast<UTool>(Food);
		if (Food == Tool) return;
		if (Thing->IsA<AHolder>()) return;
		AHolder* Me = Cast<AHolder>(Thing);
		const float Far = Thing->Reach;
		const int32 Costly = Thing->Costt();
		UThing* Made = NewObject<UThing>();
		UTool* Loaded = Soft.LoadSynchronous();
	}
};
