#pragma once
#include "Simulated.h"

USTRUCT() struct FBag { GENERATED_BODY() UPROPERTY() TArray<int32> Items; UPROPERTY() int32 Gold = 0; };
USTRUCT() struct FRing : public FMatchEvent { GENERATED_BODY() };

UCLASS()
class AShows : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 10;
	UPROPERTY() FBag Bag;
	UPROPERTY() TArray<int32> List;
	UPROPERTY() TMap<FString, FBag> Bags;
	UPROPERTY() TSet<int32> Seen;
	UPROPERTY() TObjectPtr<AShows> Foe;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
	float Flash = 0;
	SIMULATE() void Work();
	ON(Ring, Local) UFUNCTION() void Rang();
	COMMAND(WithOwnership) void Heal(int32 By);
	void Lose(int32 By);
	void Blink(int32 Times);
	int32 Left() const { return Hp; }
	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;
};
