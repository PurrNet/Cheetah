#pragma once
#include "Simulated.h"

// Several locals on a line are taken, but not pointers: C++ gives the * to the first name alone
UCLASS()
class ALocals : public ASimulatedActor
{
	GENERATED_BODY()
public:
	SIMULATE() void Pointers() { ALocals* A = nullptr, B; }
};
