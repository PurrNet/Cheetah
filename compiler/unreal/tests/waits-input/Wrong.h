#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) TObjectPtr<UInputAction> FireAction;

	ON(Spawned, WithOwner) FMatchTask Reads()
	{
		co_await Match::NextTick();
		if (Input::Started(FireAction)) co_return;
		if (Input::IsKeyDown(EKeys::SpaceBar)) co_return;
		const FRotator Control = Input::GetControlRotation();
		FMatchRewind Past;
		if (Match::Rewind(Past)) co_return;
		if (Pressed()) co_return;
	}

	bool Pressed() const { return Input::IsKeyDown(EKeys::F); }
};
