#pragma once
#include "Simulated.h"

USTRUCT() struct FBag { GENERATED_BODY() UPROPERTY() int32 Gold = 0; UPROPERTY() FString Label; };

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 10;
	UPROPERTY() TObjectPtr<AWrong> Foe;

	SIMULATE() void Work();
	VIEW_CALL() void Unfound();
	VIEW_CALL(Verified) UFUNCTION() int32 Says();
	VIEW_CALL() UFUNCTION() void Changes(int32& Out);
	VIEW_CALL() UFUNCTION() void Holds(FBag Bag, const TArray<int32>& List, TSubclassOf<AWrong> Kind, UStaticMesh* Mesh);
	VIEW_CALL() UFUNCTION() virtual void Rings();
	VIEW_CALL() UFUNCTION() void Takes(int32 A, int32 B = 2);
	VIEW_CALL() UFUNCTION() static void Shout(int32 A);
};

UCLASS()
class AWorse : public AWrong
{
	GENERATED_BODY()
public:
	SIMULATE() void Toil();
	virtual void Rings() override;
};
