#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Simulated.h"
#include "Marked.generated.h"

UCLASS()
class UOwnBox : public UBoxComponent
{
	GENERATED_BODY()
public:
	SIMULATE() void Step() {}
};
