#pragma once

#include "Commandlets/Commandlet.h"
#include "PurrBridgeCommandlet.generated.h"

/** -run=PurrBridge -Game=<folder>: the bridge's game (unreal/native/tests/game) run in a world of Unreal's, its cart and rider shown by Actors. */
UCLASS()
class UPurrBridgeCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	virtual int32 Main(const FString& Params) override;
};
