// What a Purr Player Spawner of the plugin's gives each player
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Guest.generated.h"

UCLASS()
class AGuest : public ASimulatedActor
{
	GENERATED_BODY()

public:
	ON(Spawned) void Arrive()
	{
		const bool bOwned = OwnerId != FPlayerID();
		UE_LOG(LogTemp, Display, TEXT("a player's: %d, at %s, facing %.0f"), bOwned, *GetActorLocation().ToString(), GetActorRotation().Yaw);
	}
};
