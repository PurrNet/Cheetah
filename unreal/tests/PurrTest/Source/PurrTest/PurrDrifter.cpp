#include "PurrDrifter.h"

void ADrifter::Drift()
{
	Ticks++;
	Rule = 1;
}

void ADrifter::Hurry()
{
	Pace = 1;
}
