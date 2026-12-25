#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Shades.generated.h"

UENUM()
enum class EShadeMode : uint8 { Up, Down };

// A machine declared and never called: its field is still the component's, so the package is still the match's
UCLASS()
class AShade : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() EShadeMode Mode = EShadeMode::Up;
	UPROPERTY() int32 Pulls = 0;

	SIMULATE() void Pull();
	void Roll();

	static inline const TStateMachine<AShade, EShadeMode> Machine = TStateMachine(&AShade::Mode).State(EShadeMode::Down, &AShade::Roll);
};
