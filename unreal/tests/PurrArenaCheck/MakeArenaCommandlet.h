#pragma once

#include "Commandlets/Commandlet.h"

#include "MakeArenaCommandlet.generated.h"

/** Makes the demo's level, /Game/Arena: `node unreal/tests/demo.mjs ... --level yes` runs it and keeps what it made. */
UCLASS()
class UMakeArenaCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Words) override;
};
