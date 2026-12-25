#include "Lamps.h"

void ALamp::Think()
{
	ThisClass::Machine.Run(this);
	if (this->Machine.TicksIn(this) > 20) Mode = ELampMode::Off;
	else if (Lit == 0) Mode = ELampMode::On;
}

void ALamp::Light()
{
	Lit++;
	Glow(Mode);
}

void ALamp::Dim()
{
	Lit = 0;
	Fade();
}

void ALamp::Glow(ELampMode Now) {}

void ALamp::Fade() {}

void AStreetLamp::Count() { Idle++; }
