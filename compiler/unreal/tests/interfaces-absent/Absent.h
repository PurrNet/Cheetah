// An interface's pure methods that a class says nothing of: a Blueprint of C++'s interface, as the plugin writes it, which Unreal
// lets be, and an abstract class, whose children have them
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"

UINTERFACE()
class UHurt : public UInterface
{
	GENERATED_BODY()
};
class IHurt
{
	GENERATED_BODY()

public:
	virtual int32 Health() const = 0;
	virtual void Hit(int32 By) = 0;
	virtual bool IsDown() const { return Health() <= 0; }
	virtual void Finish() { Hit(Health()); UE_LOG(LogTemp, Display, TEXT("left with %d"), Health()); }
	virtual void Heal() { Hit(Taken(-1)); } // What Hit is given is worked out where a class has no Hit too
	virtual int32 Taken(int32 By) { return By; }
	UFUNCTION(BlueprintNativeEvent) void Rest(int32 By);
};

UCLASS()
class ABP_Soldier_C : public ASimulatedActor, public IHurt
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Rested;
	virtual void Rest_Implementation(int32 By) override { Rested = (Rested + By); }
	virtual int32 Taken(int32 By) override { Rested += 10; return By; }
};

UCLASS(Abstract)
class AMonster : public ASimulatedActor, public IHurt
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Groans = 0;
	SIMULATE() void Groan() { if (Match::Tick() == 2 && Health() < 10) { Groans++; Hit(1); this->Hit(1); } }
};

UCLASS()
class AOrc : public AMonster
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Hp = 8;
	virtual int32 Health() const override { return Hp; }
	virtual void Hit(int32 By) override { Hp -= By; }
};

UCLASS()
class ATroll : public AMonster
{
	GENERATED_BODY()

public:
	UPROPERTY() float Hide = 30;
	virtual int32 Health() const override { return FMath::TruncToInt(Hide); }
	virtual void Hit(int32 By) override { Hide -= By * 0.5f; }
};

UCLASS()
class AWarden : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() TArray<ASimulatedActor*> All;
	SIMULATE() void Watch()
	{
		if (Match::Tick() != 4) return;
		for (ASimulatedActor* One : All)
		{
			if (IHurt* It = Cast<IHurt>(One))
			{
				It->Hit(3);
				UE_LOG(LogTemp, Display, TEXT("%d, %s"), It->Health(), It->IsDown() ? TEXT("down") : TEXT("up"));
				It->Finish();
				IHurt::Execute_Rest(One, 2);
				It->Heal();
			}
			if (const ABP_Soldier_C* Soldier = Cast<ABP_Soldier_C>(One)) UE_LOG(LogTemp, Display, TEXT("rested %d"), Soldier->Rested);
		}
	}
};
