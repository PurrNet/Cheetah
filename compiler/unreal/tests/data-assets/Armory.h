// Data assets: what a class of them has, one that derives from another, and what simulated code asks of each
#pragma once

#include "Engine/DataAsset.h"
#include "Simulated.h"
#include "Armory.generated.h"

class UTexture2D;
class ABolt;

UENUM(BlueprintType)
enum class EGrip : uint8 { OneHand, TwoHands };

USTRUCT(BlueprintType)
struct FCharge
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) float Damage = 0;
	UPROPERTY(EditAnywhere) int32 Ticks = 0;
};

USTRUCT(BlueprintType)
struct FPart
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) FString Title;
	UPROPERTY(EditAnywhere) int32 Count = 0;
};

UCLASS(BlueprintType)
class UArmoryItem : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armory") FString Title;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armory") int32 Price = 10;
	UPROPERTY(EditAnywhere) float Weight = 1;
	UPROPERTY(EditAnywhere) TObjectPtr<UTexture2D> Icon; // Unreal's alone, which the match never reads
	UPROPERTY(EditAnywhere) TMap<FName, FText> Lore;
	UPROPERTY(EditAnywhere) float Curve[3];
	UPROPERTY(EditAnywhere) TObjectPtr<UArmoryItem> Upgrade;
	UPROPERTY(EditAnywhere) TArray<FPart> Parts;

	static constexpr int32 Tax = 2;

	virtual int32 Cost(int32 Count) const { return Price * Count + Tax; }
	virtual void Tally(int32& Sum, int32 More) const;
	virtual FString Kind() const PURE_VIRTUAL(UArmoryItem::Kind, return FString(););
	UFUNCTION(BlueprintPure, Category = "Armory") bool Affordable(int32 Gold) const { return Gold >= Cost(1); }
	UFUNCTION(BlueprintPure, Category = "Armory") int32 Upgrades() const;
};

UCLASS(BlueprintType)
class UArmoryGun : public UArmoryItem
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armory") EGrip Grip = EGrip::OneHand;
	UPROPERTY(EditAnywhere) FVector Muzzle = FVector(50, 0, 0);
	UPROPERTY(EditAnywhere) TArray<FCharge> Charges;
	UPROPERTY(EditAnywhere) TSubclassOf<ABolt> Bolt;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Armory") int32 Uses = 6;

	virtual int32 Cost(int32 Count) const override { return Super::Cost(Count) * (Grip == EGrip::TwoHands ? 2 : 1); }
	virtual void Tally(int32& Sum, int32 More) const override { Sum += More * Charges.Num(); }
	virtual FString Kind() const override { return TEXT("gun"); }
	float Damage(int32 Held) const;
};

UCLASS(BlueprintType)
class UArmoryBow : public UArmoryGun
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) float Draw = 0.5f;

	virtual FString Kind() const override { return FString::Printf(TEXT("bow of %.2f"), Draw); }
};

UCLASS(BlueprintType)
class UArmoryPotion : public UArmoryItem
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Uses = 1;

	virtual FString Kind() const override { return TEXT("potion"); }
};

// One of a family of its own, asked only which it is
UCLASS(BlueprintType)
class UArmoryBadge : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Rank = 0;
};

UCLASS()
class ABolt : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() float Hurts = 0;
	UPROPERTY() TObjectPtr<UArmoryGun> From;

	ON(EarlySpawned) void Loosed();
};

UCLASS()
class ABuyer : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TObjectPtr<UArmoryItem> Item;
	UPROPERTY(EditAnywhere) UArmoryGun* Gun = nullptr;
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<UArmoryItem>> Shop;
	UPROPERTY() TMap<UArmoryItem*, int32> Bag;
	UPROPERTY(EditAnywhere) TObjectPtr<UArmoryBadge> Badge;
	UPROPERTY(EditAnywhere) TObjectPtr<UArmoryBadge> Other;
	UPROPERTY(EditAnywhere) int32 Gold = 100;

	UPROPERTY() TArray<FString> Said; // What it does, for a test to hold to Unreal's own

	SIMULATE() void Think();
	void Say(const FString& What) { Said.Add(What); }
	void Work();
	void Reads();
	void Guns();
	void Shops();
	void Fire();
	void Buy(UArmoryItem* What, int32 Count);
	COMMAND(WithSender) void Order(FPlayerID Sender, UArmoryItem* What, int32 Count) { Buy(What, Count); }
};
