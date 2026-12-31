#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Simulated.h"
#include "PurrNodes.generated.h"

/** The plugin's nodes that a graph is drawn with, each the call of Unreal's own that its C++ has. */
UCLASS()
class UPurrMatchNodes : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Match", meta = (DeterminesOutputType = "Class"))
	static ASimulatedActor* MatchSpawn(TSubclassOf<ASimulatedActor> Class, FVector Location, FRotator Rotation) { return Match::Spawn(Class, Location, Rotation); }

	UFUNCTION(BlueprintCallable, Category = "Match", meta = (DefaultToSelf = "Ignore"))
	static bool MatchLineTrace(FVector Start, FVector End, AActor* Ignore, FHitResult& Hit, TEnumAsByte<ECollisionChannel> Channel = ECC_Visibility) { return Match::LineTrace(Hit, Start, End, Ignore, Channel); }
};
