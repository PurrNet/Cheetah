// Fields the match and this machine watch
#pragma once

#include "Simulated.h"
#include "Changed.generated.h"

UENUM()
enum class EHeat : uint8 { Cold, Warm, Hot };

USTRUCT()
struct FScore
{
	GENERATED_BODY()
	UPROPERTY() int32 Kills = 0;
	UPROPERTY() float Best = 0;
};

UCLASS()
class UFuel : public USimulatedComponent
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Left = 3;
	UPROPERTY() int32 Refills = 0;

	SIMULATE() void Burn() { if (Match::Tick() % 2 == 0 && Left > 0) Left--; }
	ON_CHANGED(Left) void Refill(int32 Was)
	{
		if (Left > 0) return;
		Left = Was + 2; // A change of its own is heard in the next round
		Refills++;
	}
	ON_CHANGED(Left, Local) UFUNCTION() void ShowLeft(int32 Was, int32 Now);

	int32 LeftShown = -1; // This machine's
};

UCLASS()
class AForge : public ASimulatedActor
{
	GENERATED_BODY()

public:
	AForge() { Fuel = CreateDefaultSubobject<UFuel>(TEXT("Fuel")); }

	UPROPERTY() TObjectPtr<UFuel> Fuel;
	UPROPERTY() int32 Hp = 10;
	UPROPERTY() EHeat Heat = EHeat::Cold;
	UPROPERTY() FScore Score;
	UPROPERTY() FVector Aim = FVector::ZeroVector;
	UPROPERTY() ASimulatedActor* Target = nullptr;
	UPROPERTY() int32 Lost = 0;
	UPROPERTY() int32 Rises = 0;
	UPROPERTY() int32 Heard = 0;
	UPROPERTY() float Turned = 0;

	SIMULATE() void Work()
	{
		if (Match::Tick() == 2) Hp -= 4;
		if (Match::Tick() == 3) { Hp += 1; Heat = EHeat::Hot; Score.Kills = 2; }
		if (Match::Tick() == 4) { Aim.X = 100; Target = this; }
		if (Match::Tick() == 5) Hp += 0; // No change, so nobody hears it
	}

	SIMULATE(After = Work) virtual void Say()
	{
		if (Match::Tick() > 8) return; // The other's to say: two in a tick may be in either order
		UE_LOG(LogTemp, Display, TEXT("%d: hp %d, lost %d, rises %d, heat %d, heard %d, turned %.0f, fuel %d, refills %d"), Match::Tick(), Hp, Lost, Rises, (int32)Heat, Heard,
			Turned, Fuel->Left, Fuel->Refills);
	}

	ON_CHANGED(Hp) void Weaken(int32 Was)
	{
		if (Was > Hp) Lost += Was - Hp;
	}
	ON_CHANGED(Hp, After = Weaken) void Count(int32 Was, int32 Now)
	{
		Was = Now - Was; // A parameter is the method's own to change
		if (Was > 0 && Lost > 0) Rises++;
	}
	ON_CHANGED(Heat) void Cool(EHeat Was) { if (Was == EHeat::Cold) Heat = EHeat::Warm; }
	ON_CHANGED(Score) void Scored(const FScore& Was) { Heard += Score.Kills - Was.Kills; }
	ON_CHANGED(Aim) virtual void Turn(const FVector& Was) { Turned += (Aim - Was).Size(); }
	ON_CHANGED(Target) void Found(ASimulatedActor*) { Heard += 10; }
	ON_CHANGED(Lost) FMatchTask Mend(int32 Was) // One that waits
	{
		const int32 Owed = Lost - Was;
		co_await Match::Wait(0.05f);
		Hp += Owed;
	}

	ON_CHANGED(Hp, Local) UFUNCTION() void ShowHp(int32 Was);
	ON_CHANGED(Hp, Local, WithOwner) UFUNCTION() void FlashHud();
	ON_CHANGED(Hp, Local, Verified) UFUNCTION() void SaveHp(int32 Was, int32 Now);
	ON_CHANGED(Aim, Local) UFUNCTION() void ShowAim(const FVector& Was, const FVector& Now);
	ON_CHANGED(Target, Local) UFUNCTION() void ShowTarget(ASimulatedActor* Was, ASimulatedActor* Now);

	// This machine's: what each of those was handed
	int32 Shows = 0, HpWas = 0, Flashes = 0, Saves = 0, Saved = 0, AimsShown = 0;
	FVector AimShown = FVector::ZeroVector;
	bool bTargetWas = true;
	TWeakObjectPtr<AActor> TargetShown;
};

UCLASS()
class ABigForge : public AForge
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Big = 0;

	ON_CHANGED(Hp) void Louder() { Big++; } // A field of what it derives from
	virtual void Turn(const FVector& Was) override { Super::Turn(Was); Big += 100; }
	virtual void Say() override
	{
		if (Match::Tick() == 9) UE_LOG(LogTemp, Display, TEXT("big %d: hp %d, lost %d, rises %d, heard %d, turned %.0f"), Big, Hp, Lost, Rises, Heard, Turned);
	}
	void ByHand() { Weaken(50); }
	ON(Spawned) void Begin() { ByHand(); }
};
