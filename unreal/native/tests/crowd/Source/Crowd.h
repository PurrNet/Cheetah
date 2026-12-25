#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Crowd.generated.h"

USTRUCT()
struct FBeat : public FMatchEvent { GENERATED_BODY()  UPROPERTY() int32 Count = 0; };

/** One of ten thousand, which stands until it's told to walk. */
UCLASS()
class AWalker : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Number = 0;
	UPROPERTY() int32 Steps = 0;
	UPROPERTY() int32 Health = 100;
	UPROPERTY() bool bWalks = false;
	UPROPERTY() bool bBeats = false;

	SIMULATE() void Step();
	ON(Beat, Local) UFUNCTION() void Heard(const FBeat& Beat);
};

/** One that comes and goes among them. */
UCLASS()
class AGuest : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Life = 30;

	SIMULATE() void Age();
};

/** Tells the others what to do, as the measurement asks. */
UCLASS()
class ACrowd : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() bool bInvites = false;
	UPROPERTY() bool bLades = false;

	/** One in Each walks from now on, none at 0. */
	COMMAND(WithSender) void Walk(FPlayerID Sender, int32 Each);
	/** The first Count say a Beat every tick. */
	COMMAND(WithSender) void Beat(FPlayerID Sender, int32 Count);
	/** A guest comes every tick, and goes 30 later. */
	COMMAND(WithSender) void Invite(FPlayerID Sender, bool bOn);
	/** Count guests at once, which go 30 ticks later. */
	COMMAND(WithSender) void Bring(FPlayerID Sender, int32 Count);
	/** Each walker has what no Actor shows from the next tick on (rig.purr). */
	COMMAND(WithSender) void Lade(FPlayerID Sender);
	SIMULATE() void Come();
};
