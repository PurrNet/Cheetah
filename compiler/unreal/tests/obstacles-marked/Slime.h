#pragma once

#include "CoreMinimal.h"
#include "NavModifierComponent.h"
#include "Simulated.h"
#include "Slime.generated.h"

UCLASS()
class USlimeComponent : public UNavModifierComponent
{
	GENERATED_BODY()
public:
	SIMULATE() void Spread() { }
};
