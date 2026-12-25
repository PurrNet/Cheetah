#pragma once

#include "Combat.purr.h"
#include "Rules/Combat.Rules.purr.h"
#include "Rules/Scoring.purr.h"
#include "Simulated.h"
#include "Fighter.generated.h"

// The project's own .purr files, called from its C++
UCLASS()
class AFighter : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere)
	FCombatStats Stats;

	UPROPERTY(EditAnywhere)
	ECombatStance Stance = ECombatStance::Guard;

	UPROPERTY()
	TArray<FCombatStats> Others;

	UPROPERTY()
	AFighter* Rival = nullptr;

	UPROPERTY()
	int32 Score = 0;

	UPROPERTY()
	int32 Rest = 0;

	UPROPERTY()
	FCombatRulesOdds Odds;

	UPROPERTY()
	int32 Favored = 0;

	ON(Spawned)
	void Begin()
	{
		Stats = Combat::CreateStats(100);
		Others.Add(UCombatFunctions::CreateStats(40, 4.0f));
	}

	SIMULATE()
	void Fight()
	{
		Combat::Hurt(Stats, 5);
		Combat::Hurt(Others[0], 7);
		if (Rival)
		{
			Combat::Hurt(Rival->Stats, 1);
		}
		int32 Left = 0;
		Score = Combat::Third(Scoring::Worth(Stats), Left);
		Rest = Left + Combat::Sum(1);
		Combat::Third(Stats.health, Rest);
		if (Stats.stance == ECombatStance::Strike && Stats.health < 90)
		{
			Stance = Stats.stance;
			Stats.stance = ECombatStance::Guard;
		}
		FCombatPair Both;
		Both.first = Stats;
		Both.second = Others[0];
		const FCombatStats Best = Combat::Stronger(Both);
		Stats.speed += Combat::CreateStats(1).speed;
		Odds.on = Stats;
		Favored = Combat::Rules::Favor(Odds);
		UE_LOG(LogTemp, Display, TEXT("%d left, %d of %d hits, %d best, %d and %d, stance %d, speed %f, %d favored"), Stats.health, Others[0].health, Stats.hits.Num(), Best.health, Score, Rest, (int32)Stance, Stats.speed, Favored);
	}
};
