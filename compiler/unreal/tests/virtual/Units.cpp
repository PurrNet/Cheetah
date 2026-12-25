#include "Units.h"

void AUnit::Work()
{
	Ticks++;
	Cap = MaxHealth();
	if (Foe && Ticks % 3 == 0) Foe->Hurt(4, this);
	if (Ticks == 5) Send(FShove{.By = 2});
	if (Ticks == 8 && Foe) Match::Send(FAlarm{.Loud = 3});
	if (Ticks == 9 && Foe)
	{
		const int32 Total = Foe->Pay(1) + Foe->Pay(2);
		UE_LOG(LogTemp, Display, TEXT("%s makes %s pay, %d"), *Name(), *Foe->Name(), Total);
	}
	if (Ticks == 10) UE_LOG(LogTemp, Display, TEXT("%s: %d of %d, %d alarms, %d shoves, at %.0f"), *Name(), Health, Cap, Alarms, Shoves, GetActorLocation().X);
}

void AUnit::Wake()
{
	UE_LOG(LogTemp, Display, TEXT("a unit wakes, %s"), *Name());
}

void AUnit::Hear(const FAlarm& Alarm)
{
	Alarms += Alarm.Loud;
}

void AUnit::Shove(const FShove& By)
{
	Shoves += By.By;
}

void AUnit::Greet(FPlayerID Player)
{
	UE_LOG(LogTemp, Display, TEXT("%s greets, %d"), *Name(), Player == OwnerId);
}

void AUnit::Hurt(int32 Amount, AUnit* From)
{
	Health -= Amount - Armor();
	if (From->Health > 1) From->Health--;
}

void AHarvester::Work()
{
	Super::Work();
	Carried += Armor();
	if (Ticks == 10) UE_LOG(LogTemp, Display, TEXT("...carries %d, hit %d times"), Carried, Hits);
}

void AHarvester::Wake()
{
	Super::Wake();
	SetActorLocation(FVector(5, 0, 0));
}

void AHarvester::Hear(const FAlarm& Alarm)
{
	Super::Hear(Alarm);
	Alarms += 100;
}

void AHarvester::Shove(const FShove& By)
{
	AUnit::Shove(By);
	Shoves *= 10;
}

void AHarvester::Greet(FPlayerID Player)
{
	Super::Greet(Player);
	Hits = 0;
}

void AHarvester::Hurt(int32 Amount, AUnit* From)
{
	Super::Hurt(Amount, From);
	Hits++;
	Carried = 0;
}

void ABuilding::Run()
{
	if (Match::Tick() < 4) Make();
	if (Match::Tick() == 8) UE_LOG(LogTemp, Display, TEXT("made %d at %d each"), Made, Cost());
}
