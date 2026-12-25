#include "Sentinels.h"

EBehaviorStatus ASentinel::HandleStunned()
{
	if (StunnedFor == 0) return EBehaviorStatus::Failure;
	StunnedFor--;
	UE_LOG(LogTemp, Display, TEXT("%d stunned"), Match::Tick());
	return EBehaviorStatus::Success;
}

EBehaviorStatus ASentinel::Chase()
{
	AddActorWorldOffset(GetActorForwardVector() * 100);
	UE_LOG(LogTemp, Display, TEXT("%d chases to %.0f"), Match::Tick(), GetActorLocation().X);
	if (GetActorLocation().X < 300) return EBehaviorStatus::Running;
	bSees = false;
	return EBehaviorStatus::Success;
}

EBehaviorStatus ASentinel::Patrol()
{
	Steps++;
	UE_LOG(LogTemp, Display, TEXT("%d patrols, step %d"), Match::Tick(), Steps);
	if (Steps == 2) bSees = true;
	return EBehaviorStatus::Success;
}

void ASentinel::Think()
{
	Brain.Run(this);
}

EBehaviorStatus ALookout::Patrol()
{
	StunnedFor = 1;
	UE_LOG(LogTemp, Display, TEXT("%d looks about"), Match::Tick());
	return EBehaviorStatus::Success;
}

EBehaviorStatus ALookout::Shout()
{
	Shouts++;
	UE_LOG(LogTemp, Display, TEXT("%d shouts %d"), Match::Tick(), Shouts);
	return EBehaviorStatus::Success;
}

void ALookout::Command()
{
	const EBehaviorStatus Was = Said;
	Said = Orders.Run(this);
	if (Said != Was) UE_LOG(LogTemp, Display, TEXT("%d orders said %d, then %d"), Match::Tick(), static_cast<int32>(Was), static_cast<int32>(Said));
}

void AGong::Ring()
{
	Ticks++;
	if (Ticks != 6) return;
	UE_LOG(LogTemp, Display, TEXT("%d gong"), Match::Tick());
	for (ASentinel* One : Match::FindAll<ASentinel>()) ASentinel::Brain.Reset(One);
	for (ALookout* One : Match::FindAll<ALookout>()) One->Orders.Reset(One);
}
