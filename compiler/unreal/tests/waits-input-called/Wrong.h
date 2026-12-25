#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TObjectPtr<AWrong> Other;
	UPROPERTY(EditAnywhere) int32 Hp = 3;

	// What a method it calls asks of the player's input is one tick's too
	ON(Spawned, WithOwner) FMatchTask Reads()
	{
		co_await Match::NextTick();
		if (Pressed()) co_return;
	}

	// Another Actor's input is its own player's
	SIMULATE(WithOwner) void Looks()
	{
		if (Other && Other->Pressed()) Hp -= 1;
	}

	// ...and a class under this one may ask for it, where this one doesn't
	SIMULATE(WithOwner) void Asks()
	{
		if (Other && Other->Fires()) Hp -= 1;
	}

	bool Pressed() const { return Input::IsKeyDown(EKeys::F); }
	virtual bool Fires() const { return false; }
};

UCLASS()
class AWorse : public AWrong
{
	GENERATED_BODY()

public:
	virtual bool Fires() const override { return Pressed(); }
};
