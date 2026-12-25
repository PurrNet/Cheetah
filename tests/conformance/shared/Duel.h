#pragma once

#include "Combat.Rules.purr.h"
#include "Combat.purr.h"
#include "Simulated.h"
#include "Duel.generated.h"

UCLASS()
class ADuel : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() FCombatStats stats;
	UPROPERTY() ECombatStance stance = ECombatStance::Guard;
	UPROPERTY() int32 turn = 0;
	UPROPERTY() FCombatRulesMark mark;
	UPROPERTY() int32 reach = 0;
	UPROPERTY() int32 latest = 0;

	SIMULATE()
	void Fight()
	{
		turn += 1;
		stance = ECombatStance::Strike;
		if (turn % 4 == 0) stance = ECombatStance::Guard;
		stats = Combat::Advance(stats, stance, turn);
		latest = stats.hits.Num() * 100 + stats.hits.Last();
		if (turn == 1) mark = Combat::Rules::Start();
		mark = Combat::Rules::Place(mark, FIntPoint(turn, 1), turn);
		reach = mark.cell.X + mark.cell.Y * 10 + int32(mark.weights.W * 4.0f);
		if (mark.zone == ECombatRulesZone::Near) reach += 10000;
	}
};
