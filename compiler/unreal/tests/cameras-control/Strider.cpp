#include "Strider.h"

void AStrider::Walk()
{
	const FRotator Facing(0, Input::GetControlRotation().Yaw, 0);
	AddActorWorldOffset(Facing.Vector() * Speed * Match::DeltaTime());
}
