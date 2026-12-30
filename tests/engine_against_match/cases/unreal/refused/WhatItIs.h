#pragma once

#include "Shapes.h"
#include "WhatItIs.generated.h"

// Asks another Actor for its class
UCLASS()
class AWhatItIs : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<ASimulatedActor> Other;
	UPROPERTY() bool bCrate = false;
	SIMULATE() void Work() { bCrate = Other && Other->IsA<ACrate>(); }
};
