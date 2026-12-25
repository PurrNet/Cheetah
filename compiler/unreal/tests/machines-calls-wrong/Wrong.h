#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UENUM()
enum class EMode : uint8 { Idle, Walk };

// Machines declared right, then called wrong
UCLASS()
class ABase : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() EMode Mode = EMode::Idle;
	UPROPERTY() int32 Steps = 0;
	UPROPERTY() ABase* Other = nullptr;

	SIMULATE() void Think();
	void Walk();

	static inline const TStateMachine<ABase, EMode> Machine = TStateMachine(&ABase::Mode).State(EMode::Walk, nullptr, &ABase::Walk);
	static inline const TStateMachine<ABase, EMode> Idle = TStateMachine(&ABase::Mode).State(EMode::Idle, &ABase::Walk);
};

UCLASS()
class ASub : public ABase
{
	GENERATED_BODY()
public:
	SIMULATE() void Step();
};
