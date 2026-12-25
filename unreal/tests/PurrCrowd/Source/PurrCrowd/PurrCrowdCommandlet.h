#pragma once

#include "Commandlets/Commandlet.h"
#include "GameFramework/Actor.h"
#include "PurrCrowdCommandlet.generated.h"

/** An Actor of no match, as small as a simulated one: what Unreal takes for one by itself. */
UCLASS()
class APlain : public AActor
{
	GENERATED_BODY()

public:
	APlain() { SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Place"))); }
};

/** -run=PurrCrowd -Game=<folder>: ten thousand Actors of the crowd's game (unreal/native/tests/crowd), and what a frame of them costs. */
UCLASS()
class UPurrCrowdCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};
