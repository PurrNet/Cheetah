#include "Unrun.h"

void AUnrun::Think()
{
	if (Machine.TicksIn(this) > 10) Machine.Restart(this);
}

void AUnrun::Walk() { }
