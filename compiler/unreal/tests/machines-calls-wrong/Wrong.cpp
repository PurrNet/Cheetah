#include "Wrong.h"

void ABase::Think()
{
	Machine.Run(this);
	if (Other != nullptr) Machine.Run(Other);
	auto Held = Machine;
	auto Scoped = ABase::Machine;
	if (Other != nullptr) Other->Machine.Run(Other);
	Idle.Restart(this);
}

void ABase::Walk() { Steps++; }

void ASub::Step() { Machine.Run(this); }
