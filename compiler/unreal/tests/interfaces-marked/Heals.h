// An interface runs nothing itself: the mark goes in the class
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "UObject/Interface.h"
#include "Heals.generated.h"

UINTERFACE()
class UHeals : public UInterface
{
	GENERATED_BODY()
};

class IHeals
{
	GENERATED_BODY()

public:
	SIMULATE() virtual void Heal() = 0;
};

UCLASS()
class AWell : public ASimulatedActor, public IHeals
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Water = 5;

	virtual void Heal() override { Water--; }
};
