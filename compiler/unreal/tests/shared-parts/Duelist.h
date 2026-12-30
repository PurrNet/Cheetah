#pragma once

#include "Duel.purr.h"
#include "Rules/Pawn.purr.h"
#include "Rules/Spin.purr.h"
#include "Simulated.h"
#include "Duelist.generated.h"

// One with more to it, and code of its own
UCLASS()
class UTank : public UDuelPlayer
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Shells = 4;

	ON(EarlySpawned) void Load();
	SIMULATE(Before = ADuelist::Fight) void Fire();
	ON_CHANGED(health) void Struck(int32 Was);
};

// The project's own components from Purr, on an Actor of its C++
UCLASS()
class ADuelist : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ADuelist();

	UPROPERTY(VisibleAnywhere) UDuelPlayer* Player;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USpin> Spin;
	UPROPERTY(VisibleAnywhere) UPurrPawn* Pawn;
	UPROPERTY() ADuelist* Rival = nullptr;
	UPROPERTY() int32 Ticks = 0;

	SIMULATE() void Fight();
	virtual void Tick(float DeltaSeconds) override { Shine = Player->glow; }
	float Shine = 0;
};

UCLASS()
class ATankCrew : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ATankCrew() { Tank = CreateDefaultSubobject<UTank>(TEXT("Tank")); }

	UPROPERTY(VisibleAnywhere) TObjectPtr<UTank> Tank;
};
