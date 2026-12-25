// Interfaces: what Actors of several classes answer to, reached by a pointer, a TScriptInterface, a Cast and Execute_
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "UObject/Interface.h"
#include "UObject/ScriptInterface.h"
#include "Damageable.generated.h"

class AGunner;

UINTERFACE(BlueprintType)
class UDamageable : public UInterface
{
	GENERATED_BODY()
};

class IDamageable
{
	GENERATED_BODY()

public:
	virtual void TakeHit(int32 Amount, AGunner* From) = 0;
	virtual int32 Health() const = 0;
	virtual int32 Armor() const { return 0; }
	virtual bool IsDown() const; // By what else it answers to
	virtual void Flash(int32 Times) {} // One class of it shows one
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent) void Mend(int32 By);
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent) int32 Worth(bool bSold) const;
	static int32 Least(int32 A, int32 B) { return A < B ? A : B; }
};

UINTERFACE()
class UCarried : public UDamageable
{
	GENERATED_BODY()
};

class ICarried : public IDamageable // One that has another's too
{
	GENERATED_BODY()

public:
	static constexpr int32 Heaviest = 50;
	virtual float Weight() const { return FMath::Min(Health() * 0.5f, Heaviest); }
	virtual bool Lift(float By, float& Left) = 0; // It says how much is left too
};

UCLASS()
class AStrongbox : public ASimulatedActor, public ICarried
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Hp = 20;
	UPROPERTY() int32 Dents = 0;
	UPROPERTY() float Raised = 0;

	virtual void TakeHit(int32 Amount, AGunner* From) override;
	virtual int32 Health() const override { return Hp; }
	virtual bool Lift(float By, float& Left) override;
	virtual int32 Worth_Implementation(bool bSold) const override { return bSold ? Hp : Hp / 2; }
	VIEW_CALL() UFUNCTION() virtual void Flash(int32 Times) override;

	int32 Flashes = 0;
};

UCLASS()
class ABrawler : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Hits = 30;
	UPROPERTY() int32 Mended = 0;
};

UCLASS()
class ASergeant : public ABrawler, public IDamageable // Its base has none of it
{
	GENERATED_BODY()

public:
	virtual void TakeHit(int32 Amount, AGunner* From) override { Hits -= Amount - Armor(); }
	virtual int32 Health() const override { return Hits; }
	virtual int32 Armor() const override { return 1; }
	virtual void Mend_Implementation(int32 By) override { Mended += By; Hits += By; }
};

UCLASS()
class ACaptain : public ASergeant // What its base answers to, it does, in its own way
{
	GENERATED_BODY()

public:
	virtual int32 Armor() const override { return ASergeant::Armor() + 2; }
	virtual int32 Worth_Implementation(bool bSold) const override { return 1000; }
};

UCLASS()
class UBuckler : public USimulatedComponent, public ICarried // A component's answer, of whichever Actor has it
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Left = 12;

	virtual void TakeHit(int32 Amount, AGunner* From) override { Left -= Amount; }
	virtual int32 Health() const override { return Left; }
	virtual float Weight() const override { return ICarried::Weight() + Heaviest; }
	virtual bool Lift(float By, float& Rest) override { Rest = Weight() - By; return Rest <= 0; }
	virtual void Mend_Implementation(int32 By) override { Left += By; }
};

UCLASS()
class AWatchman : public ASimulatedActor // It answers to nothing itself
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBuckler> Shield;
	UPROPERTY() TScriptInterface<IDamageable> Own;

	AWatchman() { Shield = CreateDefaultSubobject<UBuckler>(TEXT("Shield")); }
	SIMULATE() void Hold();
	void Take();
};

UCLASS()
class AGunner : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TScriptInterface<IDamageable> Target;
	UPROPERTY(EditAnywhere) TArray<TScriptInterface<IDamageable>> All;
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<ASimulatedActor>> Everyone;
	UPROPERTY() TScriptInterface<IDamageable> Ordered;
	UPROPERTY() TMap<int32, TScriptInterface<IDamageable>> Known;
	UPROPERTY() TArray<int32> Said;
	UPROPERTY() int32 Shots = 0;
	UPROPERTY() int32 Force = 3;

	int32 Struck = 0; // This machine's own
	FString Answered;

	SIMULATE() void Fire();
	COMMAND(WithSender) void Order(FPlayerID Sender, TScriptInterface<IDamageable> At, int32 By) { Ordered = At; if (At) { At->TakeHit(By, this); Say(At->Health()); Shows(At, By); } }
	VIEW_CALL() UFUNCTION() void Shows(const TScriptInterface<IDamageable>& What, int32 By);
	void Work();
	void Parts();

private:
	void Say(int32 What) { Said.Add(What); }
	int32 Weigh(const IDamageable* Of, int32 By) const { return Of ? Of->Health() * By : -1; }
	void Strike(IDamageable& What) { What.TakeHit(1, this); }
	TScriptInterface<IDamageable> Weakest() const;
	IDamageable* First() const { return All.Num() ? All[0].GetInterface() : nullptr; }
};
