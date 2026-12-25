// Which classes have something for Unreal to call each frame
#pragma once

#include "Simulated.h"
#include "Idle.generated.h"

/** Match::Tick and Stages::Tick are the match's. */
UCLASS()
class ACrate : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Age = 0;
	SIMULATE(Before = Stages::Tick) void Grow() { Age = Match::Tick(); }
};

UCLASS()
class ALamp : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Light = 0;
	virtual void Tick(float DeltaSeconds) override;
};

/** Its base's Tick is its own. */
UCLASS()
class ASpotlight : public ALamp
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Width = 0;
};

/** In the editor alone, which leaves a frame's drawing there. */
UCLASS()
class ASensor : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Seen = 0;
#if WITH_EDITOR
	virtual void Tick(float DeltaSeconds) override;
#endif
};

UCLASS()
class ADoor : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Open = 0;
	virtual void TickActor(float DeltaTime, ELevelTick TickType, FActorTickFunction& ThisTickFunction) override;
};

UCLASS()
class UFuse : public USimulatedComponent
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Left = 0;
};

UCLASS()
class UGlow : public USimulatedComponent
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Heat = 0;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
};
