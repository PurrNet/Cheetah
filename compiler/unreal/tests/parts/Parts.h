#pragma once

#include "CoreMinimal.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Parts.generated.h"

USTRUCT()
struct FHarm : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Amount = 1;
};

// What any Actor may have, with its own code
UCLASS(meta = (BlueprintSpawnableComponent))
class UHealth : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health") int32 Hp = 10;
	UPROPERTY() int32 Healed = 0;
	UPROPERTY() int32 Woken = 0;

	SIMULATE(Before = AKnight::March) void Regenerate();
	ON(EarlySpawned) void Wake();
	ON(Harm) void Hurt(const FHarm& Harm);
	ON(Harm, Local) UFUNCTION() void Flash(const FHarm& Harm);
	COMMAND(WithSender) void Cheat(FPlayerID Sender, int32 By);

	void Heal(int32 By);
	bool IsFull() const { return Hp >= 10; }
	virtual void BeginPlay() override { Super::BeginPlay(); Began = Woken; }
	int32 Flashes = 0, Began = 0; // This machine's
};

// Derives from another, and reaches the Actor and its other components
UCLASS()
class UArmor : public UHealth
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) int32 Plates = 2;
	ON(Harm) void Dent(const FHarm& Harm);
};

UCLASS()
class UPack : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Things;
	UPROPERTY() TObjectPtr<ASimulatedActor> Last;
	void Keep(int32 Thing, ASimulatedActor* From);
	SIMULATE(After = AKnight::March) void Carry();
};

UCLASS()
class AKnight : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AKnight();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UArmor> Armor;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPack> Pack;
	UPROPERTY() TObjectPtr<AKnight> Foe;
	UPROPERTY() int32 Ticks = 0;

	SIMULATE() void March();
};
