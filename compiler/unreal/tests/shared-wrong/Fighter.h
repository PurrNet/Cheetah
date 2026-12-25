#pragma once

#include "Combat.purr.h"
#include "Simulated.h"
#include "Fighter.generated.h"

UCLASS()
class AFighter : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() FCombatStats Stats;
	UPROPERTY() FCombatMarked Mark;
	UPROPERTY() ECombatStance Stance = ECombatStance::Guard;
	UPROPERTY() int32 Score = 0;

	SIMULATE()
	void Fight()
	{
		Score = Combat::Same(3);
		Score = Stats.Taken();
		Score = Stats.Total();
		Combat::Miss(3);
		Combat::Hurt(Stats);
		Combat::Hurt(Score, 5);
		Combat::Hurt(Combat::CreateStats(5), 5);
		Combat::Third(Score, 5);
		Stats.armor = 3;
		Stance = ECombatStance::Run;
	}
};
