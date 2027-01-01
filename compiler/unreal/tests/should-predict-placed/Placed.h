#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Placed.generated.h"

// Where a SHOULD_PREDICT method is written, and what stands in for it
UCLASS()
class APlaced : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FPlayerID Target;

	SHOULD_PREDICT() virtual bool Renamed(FPlayerID Player) const { return Target == Player; }
	SHOULD_PREDICT() bool Hidden(FPlayerID Player) const { return Target == Player; }
};

UCLASS()
class ALess : public APlaced
{
	GENERATED_BODY()
public:
	SIMULATE() virtual bool Renamed(FPlayerID Player) const override { return true; } // Its base's is asked
	SHOULD_PREDICT() bool Hidden(FPlayerID Player) const { return true; }
};

// An interface says what there is, and the class that has it is asked
UINTERFACE()
class UStalks : public UInterface
{
	GENERATED_BODY()
};

class IStalks
{
	GENERATED_BODY()
public:
	SHOULD_PREDICT() virtual bool Follows(FPlayerID Player) const = 0;
};

UCLASS()
class AHound : public ASimulatedActor, public IStalks
{
	GENERATED_BODY()
public:
	virtual bool Follows(FPlayerID Player) const override { return OwnerId == Player; }
};

// Nothing asks these
UCLASS()
class UPlainThing : public UObject
{
	GENERATED_BODY()
public:
	SHOULD_PREDICT() bool Asks(FPlayerID Player) const { return true; }
};

USTRUCT()
struct FPlain
{
	GENERATED_BODY()
	SHOULD_PREDICT() bool Asks(FPlayerID Player) const { return true; }
};

SHOULD_PREDICT() inline bool Loose(FPlayerID Player) { return true; }
