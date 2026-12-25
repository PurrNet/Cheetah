#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Knights.generated.h"

UENUM()
enum class EBlow : uint8 { Light, Heavy };

USTRUCT()
struct FStruck : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Amount = 1;
};

// A class's own, with no Actor: the match's banner
UCLASS()
class ABanner : public ASimulatedActor
{
	GENERATED_BODY()
public:
	VIEW_CALL() UFUNCTION() static void Flash(int32 Hp, FVector At);
	VIEW_CALL(Verified) UFUNCTION() static void Tolled(const FString& Words);
};

UCLASS()
class AKnight : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 10;
	UPROPERTY() TObjectPtr<AKnight> Rival;
	UPROPERTY() TObjectPtr<UAudioComponent> HitSound;
	float Glowing = 0;

	ON(Struck) void Hurt(const FStruck& Struck);
	SIMULATE() void Work();
	void Fall();

	VIEW_CALL() UFUNCTION() void PlayHit(int32 Amount, EBlow Blow = EBlow::Light);
	VIEW_CALL() UFUNCTION() void Cheer(float Loud, const FVector& At);
	VIEW_CALL(Verified) UFUNCTION() void PlayDeath();
	VIEW_CALL() UFUNCTION() void Said(const FString& Words, AKnight* To, bool bLoud = false, int32 Times = -1);
	VIEW_CALL() UFUNCTION() virtual void Glow();
	VIEW_CALL() UFUNCTION() void Seen(FPlayerID By, FRotator Facing, FQuat Turn, FVector2D On, uint8 Step, int64 Stamp, double Exact);
	VIEW_CALL() UFUNCTION() void Hovered(); // Only this machine's Tick calls it
	virtual void Tick(float DeltaSeconds) override;
	ON(Struck, Local) UFUNCTION() void Flinch(const FStruck& Struck);
};

// Its Glow plays where a knight's is sent, and it has one of its own
UCLASS()
class APaladin : public AKnight
{
	GENERATED_BODY()
public:
	SIMULATE() void Pray();
	virtual void Glow() override;
	VIEW_CALL() UFUNCTION() void Blessed(int32 By);
};
