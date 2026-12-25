#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Unrun.generated.h"

UENUM()
enum class EMode : uint8 { Idle, Walk };

// A machine restarted and read, but never run
UCLASS()
class AUnrun : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() EMode Mode = EMode::Idle;

	SIMULATE() void Think();
	void Walk();

	static inline const TStateMachine<AUnrun, EMode> Machine = TStateMachine(&AUnrun::Mode).State(EMode::Walk, nullptr, &AUnrun::Walk);
};
