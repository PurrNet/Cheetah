#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Sign.generated.h"

constexpr int32 Lines = 2;

namespace Signs
{
	constexpr int32 Lines = 3;
	static const float Wide = 1.5f;
	namespace Neon
	{
		static const float Wide = Signs::Wide * 2;
	}
}

namespace Doors::Wood
{
	inline constexpr float Wide = 0.5f;
}

UCLASS()
class ASign : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FString Says = TEXT("Open");

	SIMULATE() void Read();
};
