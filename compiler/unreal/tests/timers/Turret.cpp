#include "Turret.h"

void UShield::Start()
{
	GetWorld()->GetTimerManager().SetTimer(Charging, this, &UShield::Recharge, 0.5f, true);
}

void UShield::Recharge()
{
	Charge++;
	if (Charge == 3)
	{
		GetWorld()->GetTimerManager().ClearTimer(Charging);
		UE_LOG(LogTemp, Display, TEXT("%d: shield %d at %d, valid %d"), Number, Charge, Match::Tick(), Charging.IsValid());
	}
}

ATurret::ATurret()
{
	Shield = CreateDefaultSubobject<UShield>(TEXT("Shield"));
}

void ATurret::Step()
{
	Age++;
	FTimerManager& Timers = GetWorldTimerManager();
	if (Age == 1)
	{
		Timers.SetTimer(Firing, this, &ATurret::Fire, Rate, true, 0.1f);
		FTimerHandle Unused;
		Timers.SetTimer(Unused, this, &ATurret::Cooled, 1);
		Timers.SetTimerForNextTick(this, &ThisClass::Next);
		FTimerManagerTimerParameters How;
		How.bLoop = true;
		How.bMaxOncePerFrame = true;
		How.FirstDelay = 0.1f;
		Timers.SetTimer(Fast, this, &ATurret::Tock, 0.007f, How); // Once a tick, though it's due in some twice
		Timers.SetTimer(Slow, this, &ATurret::Tock, 0.5f, { .bLoop = true, .FirstDelay = 0 });
	}
	if (Age == 5)
	{
		Timers.PauseTimer(Firing);
		UE_LOG(LogTemp, Display, TEXT("%d: paused: %d, active %d, exists %d, %.2f left of %.2f"), Number, Timers.IsTimerPaused(Firing), Timers.IsTimerActive(Firing), Timers.TimerExists(Firing),
			Timers.GetTimerRemaining(Firing), Timers.GetTimerRate(Firing));
	}
	if (Age == 15) Timers.UnPauseTimer(Firing);
	if (Age == 20)
	{
		Timers.SetTimer(Cooling, this, &ATurret::Never, 0.2f);
		Timers.SetTimer(Cooling, this, &ATurret::Cooled, 0.3f); // In its place
		UE_LOG(LogTemp, Display, TEXT("%d: cooling, %.2f gone"), Number, Timers.GetTimerElapsed(Cooling));
	}
	if (Age == 40)
	{
		FTimerHandle Same = Firing;
		Kept = Same;
		Timers.SetTimer(Kept, this, &ATurret::Fire, 0); // A rate of 0 clears it
		UE_LOG(LogTemp, Display, TEXT("%d: %d and %d"), Number, Timers.TimerExists(Firing), Kept.IsValid());
		Firing = FTimerHandle();
	}
	if (Age == 50) Timers.ClearAllTimersForObject(this);
}

void ATurret::Tock()
{
	Tocks++;
	FTimerManager& Timers = GetWorldTimerManager();
	if (Tocks == 1 || Tocks == 6)
	{
		UE_LOG(LogTemp, Display, TEXT("%d: tock %d at %d, %.3f left"), Number, Tocks, Match::Tick(), Timers.GetTimerRemaining(Fast));
	}
	if (Tocks == 6) Timers.ClearTimer(Fast);
}

void ATurret::Fire()
{
	Shots++;
	UE_LOG(LogTemp, Display, TEXT("%d: shot %d at %d"), Number, Shots, Match::Tick());
}

void ATurret::Cooled()
{
	UE_LOG(LogTemp, Display, TEXT("%d: cooled at %d, active %d"), Number, Match::Tick(), GetWorldTimerManager().IsTimerActive(Cooling));
}

void ATurret::Next()
{
	UE_LOG(LogTemp, Display, TEXT("%d: next at %d"), Number, Match::Tick());
	if (Match::Tick() < 4) GetWorldTimerManager().SetTimerForNextTick(this, &ATurret::Next);
}

void ATurret::Never()
{
	UE_LOG(LogTemp, Display, TEXT("%d: never"), Number);
}

void ATwinTurret::Aim()
{
	GetWorldTimerManager().SetTimer(Second, FTimerDelegate::CreateUObject(this, &ATwinTurret::FireSecond), 0.02f, true);
}

void ATwinTurret::Fire()
{
	Super::Fire();
	UE_LOG(LogTemp, Display, TEXT("%d: and its twin"), Number);
}

// Faster than the match's ticks: more than once in some of them
void ATwinTurret::FireSecond()
{
	Shots += 100;
	if (Shots >= 700)
	{
		UE_LOG(LogTemp, Display, TEXT("%d: second done at %d"), Number, Match::Tick());
		GetWorldTimerManager().ClearTimer(Second);
	}
}

void AFlareTurret::Lights()
{
	FTimerHandle Unused;
	GetWorldTimerManager().SetTimer(Unused, this, &AFlareTurret::Flare, 0.1f, true);
}

void AFlareTurret::Fire()
{
	Super::Fire();
	UE_LOG(LogTemp, Display, TEXT("%d: with a flare"), Number);
}

void AFlareTurret::Flare()
{
	Tocks++;
}

void AJammer::Jam()
{
	Age++;
	if (!IsValid(Target)) return;
	if (Age == 25) GetWorldTimerManager().PauseTimer(Target->Firing);
	if (Age == 26) UE_LOG(LogTemp, Display, TEXT("%d: jammed, %.2f left, shield %.2f"), Number, Left(Target->Firing), Left(Target->Shield->Charging));
	if (Age == 30) GetWorldTimerManager().SetTimer(Forced, Target.Get(), &ATurret::Fire, 0.1f);
	if (Age == 32) GetWorldTimerManager().UnPauseTimer(Target->Firing);
	if (Age == 45) GetWorldTimerManager().ClearAllTimersForObject(Target);
}

float AJammer::Left(FTimerHandle Of)
{
	return GetWorldTimerManager().GetTimerRemaining(Of);
}

void ATimeFuse::Light()
{
	GetWorldTimerManager().SetTimer(Burning, this, &ATimeFuse::Burn, 0.005f, true, 0.1f);
}

// Three times a tick, and never once it's gone
void ATimeFuse::Burn()
{
	Burns++;
	FTimerManager& Timers = GetWorldTimerManager();
	UE_LOG(LogTemp, Display, TEXT("%d: burns %d at %d, active %d, %.2f left"), Number, Burns, Match::Tick(), Timers.IsTimerActive(Burning), Timers.GetTimerRemaining(Burning));
	if (Burns == 4) Timers.PauseTimer(Burning);
	if (Burns == 4) Timers.UnPauseTimer(Burning); // From the next tick on
	if (Burns == 6) Destroy();
}
