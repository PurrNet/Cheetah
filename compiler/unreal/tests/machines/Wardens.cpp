#include "Wardens.h"

void AWarden::Think()
{
	Machine.Run(this);
	Temper.Run(this);
}

void AWarden::Patrol()
{
	Steps++;
	UE_LOG(LogTemp, Display, TEXT("%d patrol %d"), Match::Tick(), Steps);
	if (Steps == 3) Mode = EWardenMode::Chase;
}

void AWarden::Shout()
{
	Speed = 600;
	Mood = EWardenMood::Angry;
	UE_LOG(LogTemp, Display, TEXT("%d shout"), Match::Tick());
}

void AWarden::Chase()
{
	AddActorWorldOffset(GetActorForwardVector() * Speed * Match::DeltaTime());
	UE_LOG(LogTemp, Display, TEXT("%d chase, %d in it, at %.0f"), Match::Tick(), Machine.TicksIn(this), GetActorLocation().X);
	if (Machine.TicksIn(this) >= 2) Mode = EWardenMode::Attack;
}

void AWarden::Calm()
{
	Speed = 0;
	UE_LOG(LogTemp, Display, TEXT("%d calm"), Match::Tick());
}

void AWarden::Swing()
{
	Swings++;
	UE_LOG(LogTemp, Display, TEXT("%d swing %d, %d in it"), Match::Tick(), Swings, Machine.TicksIn(this));
	if (Swings == 2) Machine.Restart(this);
	if (Swings == 4) Mode = EWardenMode::Chase;
}

void AWarden::Fume() { UE_LOG(LogTemp, Display, TEXT("%d fume"), Match::Tick()); }
