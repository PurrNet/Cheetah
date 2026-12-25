#pragma once
#include "Simulated.h"

USTRUCT() struct FRing : public FMatchEvent { GENERATED_BODY() };

UCLASS()
class AShown : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 10;
	UPROPERTY() TObjectPtr<AShown> Foe;
	float Flash = 0;

	SIMULATE() void Work();
	COMMAND(WithOwnership) void Heal(int32 By);
	void Lose(int32 By);
	VIEW_CALL() UFUNCTION() void Writes(int32 To);
	VIEW_CALL() UFUNCTION() virtual void Plays();
	VIEW_CALL() UFUNCTION() void Reads(int32 To);
};

UCLASS()
class AUnder : public AShown
{
	GENERATED_BODY()
public:
	virtual void Plays() override;
};
