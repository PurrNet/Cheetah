#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Runner.generated.h"

UENUM()
enum class EGait : uint8 { walk, parallel, fail };

USTRUCT()
struct FMark
{
	GENERATED_BODY()
	UPROPERTY() int32 system = 0;
	UPROPERTY() int32 with = 0;
};

// Purr's own words name a property, a struct's member, an enum's, a parameter, a local and what a loop goes through, as
// any other word does
UCLASS()
class ARunner : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 fail = 3;
	UPROPERTY() EGait parallel = EGait::parallel;
	UPROPERTY() TArray<int32> indexed;
	UPROPERTY() FMark component;
	UPROPERTY() TObjectPtr<ARunner> singleton;

	SIMULATE() void Step()
	{
		int32 var = fail + this->fail;
		for (int32 mut : indexed) var += mut;
		for (int32 without = 0; without < 2; without++) var += without;
		component.system = Twice(var);
		component.with++;
		parallel = parallel == EGait::fail ? EGait::walk : EGait::fail;
		if (singleton) singleton->fail += var;
		indexed.Add(var);
		bool await = indexed.ContainsByPredicate([&](int32 null) { return null > var; });
		if (await) fail--;
	}

	int32 Twice(int32 fail) const { return fail * 2; }
};
