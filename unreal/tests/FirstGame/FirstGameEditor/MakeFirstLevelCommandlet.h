#pragma once

#include "Commandlets/Commandlet.h"

#include "MakeFirstLevelCommandlet.generated.h"

/** What a developer does by hand in step 3 of docs/pages/getting-started.md: BP_Mover, and the level with a Spawner and a camera. */
UCLASS()
class UMakeFirstLevelCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Words) override;
};
