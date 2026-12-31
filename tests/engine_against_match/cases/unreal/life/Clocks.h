#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "TimerManager.h"
#include "Clocks.generated.h"

UENUM()
enum class EClock : uint8 { Loop, Fast, FastOnce, Once, First, FirstZero, NextTick, NextTickTwice, Pause, Clear, Again, FromItself, ClearsItself, Two, Zero, Negative, Rate, InSpawned };

// A timer, what is done to it at the thirtieth tick, and in which ticks it rang
UCLASS()
class AClock : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) EClock Does = EClock::Loop;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Rings = 0;
	UPROPERTY() FString Story = TEXT("");
	UPROPERTY() float Left = 0;
	UPROPERTY() float Gone = 0;
	UPROPERTY() float Rate = 0;
	UPROPERTY() bool bActive = false;
	UPROPERTY() bool bPaused = false;
	UPROPERTY() bool bThere = false;
	UPROPERTY() FTimerHandle Handle;
	UPROPERTY() FTimerHandle Second;

	ON(Spawned) void Wind()
	{
		if (Does == EClock::InSpawned) GetWorldTimerManager().SetTimer(Handle, this, &AClock::Ring, 0.1f, true);
	}
	SIMULATE() void Go()
	{
		Ticks++;
		FTimerManager& Timers = GetWorldTimerManager();
		if (Ticks == 5)
		{
			if (Does == EClock::Loop || Does == EClock::Pause || Does == EClock::Clear || Does == EClock::Again || Does == EClock::Rate) Timers.SetTimer(Handle, this, &AClock::Ring, 0.25f, true);
			if (Does == EClock::Fast) Timers.SetTimer(Handle, this, &AClock::Ring, 0.006f, true);
			if (Does == EClock::FastOnce)
			{
				FTimerManagerTimerParameters How;
				How.bLoop = true;
				How.bMaxOncePerFrame = true;
				Timers.SetTimer(Handle, this, &AClock::Ring, 0.006f, How);
			}
			if (Does == EClock::Once) Timers.SetTimer(Handle, this, &AClock::Ring, 0.5f, false);
			if (Does == EClock::First) Timers.SetTimer(Handle, this, &AClock::Ring, 0.2f, true, 0.7f);
			if (Does == EClock::FirstZero) Timers.SetTimer(Handle, this, &AClock::Ring, 0.2f, true, 0);
			if (Does == EClock::NextTick) Timers.SetTimerForNextTick(this, &AClock::Ring);
			if (Does == EClock::NextTickTwice) Timers.SetTimerForNextTick(this, &AClock::RingAndAgain);
			if (Does == EClock::FromItself) Timers.SetTimer(Handle, this, &AClock::RingLater, 0.1f, false);
			if (Does == EClock::ClearsItself) Timers.SetTimer(Handle, this, &AClock::RingThrice, 0.1f, true);
			if (Does == EClock::Two)
			{
				Timers.SetTimer(Handle, this, &AClock::Ring, 0.2f, true);
				Timers.SetTimer(Second, this, &AClock::Tock, 0.1f, true);
			}
			if (Does == EClock::Zero) Timers.SetTimer(Handle, this, &AClock::Ring, 0, true);
			if (Does == EClock::Negative) Timers.SetTimer(Handle, this, &AClock::Ring, -1, true);
		}
		if (Ticks == 30)
		{
			if (Does == EClock::Pause) Timers.PauseTimer(Handle);
			if (Does == EClock::Clear) Timers.ClearTimer(Handle);
			if (Does == EClock::Again) Timers.SetTimer(Handle, this, &AClock::Tock, 0.4f, true);
			if (Does == EClock::Rate) Timers.SetTimer(Handle, this, &AClock::Ring, 0.05f, true);
		}
		if (Ticks == 50 && Does == EClock::Pause) Timers.UnPauseTimer(Handle);
		Left = Timers.GetTimerRemaining(Handle) * 100;
		Gone = Timers.GetTimerElapsed(Handle) * 100;
		Rate = Timers.GetTimerRate(Handle) * 100;
		bActive = Timers.IsTimerActive(Handle);
		bPaused = Timers.IsTimerPaused(Handle);
		bThere = Timers.TimerExists(Handle);
	}
	void Say(const TCHAR* What)
	{
		Rings++;
		if (Rings < 40) Story += FString::Printf(TEXT(" %s%d"), What, Ticks);
	}
	void Ring() { Say(TEXT("")); }
	void Tock() { Say(TEXT("t")); }
	void RingLater()
	{
		Say(TEXT(""));
		GetWorldTimerManager().SetTimer(Handle, this, &AClock::RingLater, 0.15f, false);
	}
	void RingThrice()
	{
		Say(TEXT(""));
		if (Rings == 3) GetWorldTimerManager().ClearTimer(Handle);
	}
	void RingAndAgain()
	{
		Say(TEXT(""));
		if (Rings < 3) GetWorldTimerManager().SetTimerForNextTick(this, &AClock::RingAndAgain);
	}
};

// Sums up the match's time
UCLASS()
class ATimes : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float Summed = 0;
	UPROPERTY() float Now = 0;
	UPROPERTY() float Delta = 0;
	UPROPERTY() float Began = -1;
	UPROPERTY() float Age = 0;
	ON(Spawned) void Begin() { Began = Match::Time() * 100; }
	SIMULATE() void Go()
	{
		Summed += Match::DeltaTime() * 100;
		Now = Match::Time() * 100;
		Delta = Match::DeltaTime() * 1000;
		Age = Now - Began;
	}
};
