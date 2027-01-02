#pragma once

#include "CoreMinimal.h"
#include "PurrAnimator.h"
#include "Simulated.h"
#include "Jabber.generated.h"

/** The jab's Strike, a Notify State: its two events have its name and Begin or End after the F. */
USTRUCT(BlueprintType)
struct FStrikeBegin : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() float Power = 1;
};

USTRUCT(BlueprintType)
struct FStrikeEnd : public FMatchEvent
{
	GENERATED_BODY()
};

/** Reaches as far as its jab's curve says, and hits while its Strike goes on. */
UCLASS()
class AJabber : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AJabber();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrAnimatorComponent> Animator;
	UPROPERTY() float Power = 0;
	static inline const FName Reach = TEXT("Reach");

	SIMULATE() void Drive();
	SIMULATE() void Watch();
	ON(StrikeBegin) void Strikes(const FStrikeBegin& Strike) { Power = Strike.Power; }
	ON(StrikeEnd) void Rests() { Power = 0; }
};

/** Sees how far that is, and a curve whose name it makes. */
UCLASS()
class ACornerman : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<AJabber> Of;
	UPROPERTY() int32 Round = 1;

	SIMULATE() void Watch();
};
