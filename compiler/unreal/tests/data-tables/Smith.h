#pragma once

#include "Engine/DataTable.h"
#include "Simulated.h"
#include "Smith.generated.h"

class UTexture2D;

UENUM(BlueprintType)
enum class EHands : uint8 { One, Two };

/** A row of DT_Weapons. */
USTRUCT(BlueprintType)
struct FWeaponRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) FString Label;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Damage = 5;
	UPROPERTY(EditAnywhere) EHands Hands = EHands::One;
	UPROPERTY(EditAnywhere) TArray<int32> Levels;
	UPROPERTY(EditAnywhere) TSubclassOf<ASimulatedActor> Bullet;
	UPROPERTY(EditAnywhere) TObjectPtr<UTexture2D> Icon;
	UPROPERTY(EditAnywhere) FDataTableRowHandle Next;
	static constexpr int32 Most = 40;

	int32 At(int32 Level) const { return FMath::Min(Damage + (Levels.IsValidIndex(Level) ? Levels[Level] : 0), Most); }
	virtual FString Said() const;
};

/** One of a table of its own, DT_Bows, which code that asks for any weapon reads too. */
USTRUCT(BlueprintType)
struct FBowRow : public FWeaponRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) float Draw = 1;
	virtual FString Said() const override { return FString::Printf(TEXT("%s, drawn in %.2f"), *Label, Draw); }
};

/** One that has what the match can't take whole. */
USTRUCT(BlueprintType)
struct FStageRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) int32 Waves = 1;
	UPROPERTY(EditAnywhere) TMap<FName, int32> Prices;
};

/** What a weapon does, kept by an Actor as a value of its own. */
UCLASS()
class ASmith : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TObjectPtr<UDataTable> Weapons;
	UPROPERTY(EditAnywhere) TObjectPtr<UDataTable> Bows;
	UPROPERTY(EditAnywhere) TObjectPtr<UDataTable> Stages;
	UPROPERTY(EditAnywhere) FDataTableRowHandle First;
	UPROPERTY() FWeaponRow Held;
	UPROPERTY() TArray<FName> Known;
	UPROPERTY() TArray<FString> Said;

	SIMULATE()
	void Think();
	/** What the match does in its first tick, and Unreal by itself where a test calls it. */
	void Work();

	/** One a player sends. */
	COMMAND(WithSender) void Take(FPlayerID Sender, FDataTableRowHandle Weapon, UDataTable* From);

	void Finds();
	void Goes();
	void Keeps();
	int32 Hits(const FWeaponRow& With, int32 Level) const { return With.At(Level) * 2; }
	const FWeaponRow* Best() const;
};
