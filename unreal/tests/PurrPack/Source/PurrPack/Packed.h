#pragma once

#include "CoreMinimal.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "Packed.generated.h"

/** Goes to the next level as a game's menu does: this program alone, to a match of that level's own. */
UCLASS()
class PURRPACK_API UPackedTravel : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	void Go();
	void Again(); // Leaves the match, starts it again as a game's Play Alone button does, and ends the program
};

/** Falls on its level's floor. Its Actor says where it came to rest, then opens the next level, or ends the program. */
UCLASS()
class PURRPACK_API APacked : public ASimulatedActor
{
	GENERATED_BODY()
public:
	APacked();
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) int32 Number = 0;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY(EditAnywhere) TSubclassOf<ASimulatedActor> Drops;

	SIMULATE() void Count();

	static void Say(const FString& Line); // Into $PURR_PACK_SAID, as a Shipping build has no log

	FName Next; // Unreal's own, as the level's name says
	bool bSaid = false;
	bool bAsked = false; // ...for the level's match
};
