// Two Unreals in a match that hides something from one of them: PurrSecretsTest.cpp
#pragma once

#include "PurrBody.h"
#include "PurrChunkViewer.h"
#include "PurrWheel.h"
#include "chunks/Islets.h"
#include "Simulated.h"
#include "PurrSecretsTest.generated.h"

class UBoxComponent;

UCLASS()
class UPurse : public USimulatedComponent
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Gold = 1;
	UPROPERTY() TArray<int32> Coins;
};

// Everyone sees one, and not what it has. A secret one, nobody sees until it's asked for
UCLASS()
class ASafe : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ASafe();

	UPROPERTY() TObjectPtr<UBoxComponent> Door;
	UPROPERTY() TObjectPtr<UPurse> Purse;
	UPROPERTY(EditAnywhere) bool bSecret = false;
	UPROPERTY(EditAnywhere) int32 Code = 0;

	int32 Shows = 0, Hides = 0, Ticks = 0, Ends = 0; // This machine's

	ON(Spawned) void Fill()
	{
		Code += 40;
		Purse->Gold = 100;
		Purse->Coins.Add(5);
		Visibility::Set<UPurse>(this, FAudience::None());
		if (bSecret) Visibility::Set(this, FAudience::None());
	}
	ON(Shown, Local) UFUNCTION() void Appear() { Shows++; }
	ON(Hidden, Local) UFUNCTION() void Vanish() { Hides++; }
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Why) override;
};

UENUM()
enum class EAsked : uint8 { ShowPurse, HidePurse, ShowSecret, HideOpen, ShowOpen, MakeOne, HideMade, ShowMade, DestroyOpen, Row, HideCoaches, ShowCoaches, Leave };

// Its wheel is an entity of its own, which stays where the coach is hidden
UCLASS()
class ACoach : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ACoach();
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() TObjectPtr<UPurrWheelComponent> Wheel;
};

// A player's, each far from the other's
UCLASS()
class ARower : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ARower() { Eyes = CreateDefaultSubobject<UPurrChunkViewerComponent>(TEXT("Eyes")); }
	UPROPERTY() TObjectPtr<UPurrChunkViewerComponent> Eyes;
};
