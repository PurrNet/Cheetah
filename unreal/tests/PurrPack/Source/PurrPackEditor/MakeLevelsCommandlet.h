#pragma once

#include "Commandlets/Commandlet.h"

#include "MakeLevelsCommandlet.generated.h"

/** Makes the levels that are packaged: two with a match, the second's floor higher, and one with none. */
UCLASS()
class UMakeLevelsCommandlet : public UCommandlet
{
	GENERATED_BODY()
public:
	virtual int32 Main(const FString& Words) override;
};
