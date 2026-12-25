// How long an Actor lasts, by Unreal's own names
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Lasts.generated.h"

// Ends when its InitialLifeSpan does, which its class's details have
UCLASS()
class AShell : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Number = 0;

	ON(Destroyed) void Gone();
};

// Says how long itself, before anything else of its is heard
UCLASS()
class ASpark : public AShell
{
	GENERATED_BODY()

public:
	ON(EarlySpawned) void Shorten();
};

// Goes off as it ends, and the first time it only smokes
UCLASS()
class AGrenade : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Number = 0;
	UPROPERTY() int32 Smoked = 0;

	virtual void LifeSpanExpired() override;
	ON(Destroyed) void Gone();
};

// ...and in its own way, as it's an AGrenade
UCLASS()
class AFlash : public AGrenade
{
	GENERATED_BODY()

public:
	virtual void LifeSpanExpired() override;
};

UCLASS()
class ALauncher : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Number = 0;
	UPROPERTY() int32 Age = 0;
	UPROPERTY() TObjectPtr<AShell> Watched;

	SIMULATE() void Step();
	ON(Destroyed) void Gone();
};
