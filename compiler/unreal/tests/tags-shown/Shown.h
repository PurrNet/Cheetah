// A tag the match's code asks for is the match's to change, and any other is this machine's own
#pragma once

#include "CoreMinimal.h"
#include "EngineUtils.h"
#include "Simulated.h"
#include "Shown.generated.h"

UCLASS()
class AShown : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() TObjectPtr<AShown> Other;
	UPROPERTY() int32 Marked = 0;

	SIMULATE() void Marks()
	{
		for (AShown* One : TActorRange<AShown>(GetWorld()))
			if (One->ActorHasTag(TEXT("Marked"))) Marked++;
	}

	virtual void Tick(float DeltaSeconds) override
	{
		Super::Tick(DeltaSeconds);
		if (Marked > 3) Tags.AddUnique(TEXT("marked"));
		if (Other) Other->Tags.Remove(FName(TEXT("Marked")));
		Tags.Add(TEXT("Glows"));
		if (Tags.Contains(TEXT("Marked"))) SetActorHiddenInGame(true);
	}
};
