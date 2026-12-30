#pragma once

#include "Simulated.h"
#include "Duel.purr.h"
#include "Duelist.generated.h"

// What C++ can't hear or send of a .purr file's, and calls of its commands that aren't right
UCLASS()
class ADuelist : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere) UDuelPlayer* Player;
	UPROPERTY() int32 Rounds = 0;

	ON(DuelOdd, Local) UFUNCTION() void Flash();
	ON(DuelOdd) void Struck() { Rounds += 1; }
	ON(DuelNone) void Missed() { Rounds += 1; }
	ON(DuelHit) void Wrong(const FDuelRoundOver& Round) { Rounds += 1; }
	ON(DuelHit, Local) UFUNCTION() void Wronged(const FDuelRoundOver& Round);

	SIMULATE() void Rest()
	{
		Player->Heal();
		Player->Heal(1, 2);
		Player->Maybe(1);
		Player->Marks(1);
		Player->Activate(1);
		Player->Nothing(1);
		Rounds = Player->Heal(1);
		Player->SendCommand<&UDuelPlayer::Heal>(1);
		Duel::Later(1);
		Duel::Nobody(1);
		Duel::Restart(1);
	}
};
