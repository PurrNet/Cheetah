#pragma once

#include "Duel.purr.h"
#include "Settings.purr.h"
#include "Spin.purr.h"
#include "Simulated.h"
#include "Fighter.generated.h"

UCLASS()
class UTank : public UDuelPlayer
{
	GENERATED_BODY()

public:
	SIMULATE() void Fire()
	{
		glow = 2;
		rows.Add(1);
	}
};

UCLASS()
class AFighter : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere) UDuelPlayer* Player;
	UPROPERTY() AFighter* Rival = nullptr;
	UPROPERTY(VisibleAnywhere) UPurrSpin* Spin;
	UPROPERTY() FDuelTwo Two;

	ON_CHANGED(Player) void Other() { }
	SIMULATE() void Fight()
	{
		Player->rows.Add(1);
		Player->isActive = true;
		Player->Health = 2;
		Player->glow = 1;
		Player->wealth = 1;
		if (!Player->Alive()) return;
		Player = Rival->Player;
		Duel::Hurt(Rival, 1);
		Duel::Hurt(Spin, 1);
		Duel::Hurt(nullptr, 1);
		Duel::Hurt(Player);
		Duel::Fresh();
		AFighter* Next = Match::Spawn<AFighter>(GetActorLocation());
		Duel::Hurt(Next->Player, 1);
		for (UPurrDuel* One : Match::FindAll<UPurrDuel>()) One->x++;
		for (UPurrSettings* One : Match::FindAll<UPurrSettings>()) One->volume++;
	}
};
