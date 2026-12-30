// What a new Actor can't be asked for: its body, to be kept by another
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Wagon.generated.h"

UCLASS()
class AWagon : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Hp = 3;
};

UCLASS()
class ADepot : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Theirs;
	UPROPERTY() int32 Hp = 0;

	SIMULATE() void Step()
	{
		AWagon* Made = Match::Spawn<AWagon>(FVector::ZeroVector);
		Hp = Made->Hp;
		Theirs = Made->FindComponentByClass<UPurrBodyComponent>();
	}
};
