#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Guards.generated.h"

// Methods a Blueprint may override: C++'s body is M_Implementation, and so is a
// C++ class's override
UCLASS()
class AGuard : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY(BlueprintReadWrite) int32 Kept = 0;
	UPROPERTY() int32 Worn = 0; // What Armor gave this tick

	SIMULATE() void Watch();
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable) int32 Armor() const;
	UFUNCTION(BlueprintNativeEvent) void Keep(int32 Coins);
	UFUNCTION(BlueprintNativeEvent) FString Name() const;
	VIEW_CALL() UFUNCTION(BlueprintNativeEvent) void Salute(int32 Times); // This machine's, whoever has its body
	VIEW_CALL() UFUNCTION(BlueprintImplementableEvent) void Cheer(const FString& Word, float Loud);

	int32 Saluted = 0;
};

UCLASS()
class ASentry : public AGuard
{
	GENERATED_BODY()
public:
	virtual int32 Armor_Implementation() const override { return Super::Armor_Implementation() + 4; }
	virtual void Keep_Implementation(int32 Coins) override;
	virtual FString Name_Implementation() const override { return TEXT("knight"); }
};

// Two steps under, overriding one of the three
UCLASS()
class AMarshal : public ASentry
{
	GENERATED_BODY()
public:
	virtual int32 Armor_Implementation() const override { return Super::Armor_Implementation() * 2; }
};


// Its bodies in the class, before and after the event, with a name of their own for what they're handed
UCLASS()
class AHorn : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Volume = 0;

	UFUNCTION(BlueprintNativeEvent) int32 Loudness(int32 By) const;
	virtual int32 Loudness_Implementation(int32 Times) const { return 11 * Times; }
	virtual void Rest_Implementation() { Volume = 0; }
	UFUNCTION(BlueprintNativeEvent) void Rest();
	VIEW_CALL() UFUNCTION(BlueprintNativeEvent) void Shine(int32 Times);
	virtual void Shine_Implementation(int32 Times) { Shone += Times; }
	int32 Shone = 0;

	SIMULATE() void Honk()
	{
		if (Volume) return;
		Rest();
		Volume = Loudness(2);
		Shine(1);
		UE_LOG(LogTemp, Display, TEXT("a horn at %d"), Volume);
	}
};
