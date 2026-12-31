#pragma once

#include "Simulated.h"
#include "Bang.purr.h"
#include "Cymbal.purr.h"
#include "Ring.purr.h"
#include "Boxer.generated.h"

USTRUCT()
struct FKnuckles
{
	GENERATED_BODY()

	UPROPERTY() int32 Each = 4;

	int32 operator()(int32 Hands) const { return Hands * Each; }
};

// An Actor with a library's component, which is told what the match says of it and sends what it asks
UCLASS()
class ABoxer : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ABoxer();

	UPROPERTY(VisibleAnywhere) URingPlayer* Player;
	UPROPERTY(VisibleAnywhere) UCymbal* Cymbal;
	/** Whether whoever joins has it, and it goes through what's in Rest */
	UPROPERTY(EditAnywhere) bool bMine = false;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Rounds = 0;
	UPROPERTY() int32 Sore = 0;

	ON(PlayerJoined) void Take(FPlayerID Who) { if (bMine) GiveOwnership(Who); }
	ON(RingHit) void Struck(const FRingHit& Hit) { Sore += Hit.damage + Hit.badge.stars; }
	ON(RingRoundOver) void Over(const FRingRoundOver& Round) { Rounds = Round.number; }
	ON(Bang) void Jolted(const FBang& Bang) { Sore += 100 * Bang.loud; }
	SIMULATE() void Rest();

	ON(RingHit, Local) UFUNCTION() void Flash(const FRingHit& Hit);
	ON(RingRoundOver, Local, Verified) UFUNCTION() void Banner(const FRingRoundOver& Round);
	ON(Bang, Local) UFUNCTION() void Heard();

	/** A button's, on this machine */
	void Potion();
	void Again();
	void Report(ASimulatedActor* Of);

	int32 Flashes = 0, Pain = 0, Banners = 0, Shown = 0, Rings = 0;
	FPlayerID By;
};
