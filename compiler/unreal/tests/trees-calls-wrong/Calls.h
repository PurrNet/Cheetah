#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Calls.generated.h"

UCLASS()
class AWorker : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Many = 3;
	UPROPERTY() AWorker* Mate = nullptr;
	EBehaviorStatus Work();
	EBehaviorStatus Bodiless();
	static inline const TBehaviorTree<AWorker> Brain = TBehaviorTree<AWorker>::Selector(&AWorker::Work);
	static inline const TBehaviorTree<AWorker> Counts = TBehaviorTree<AWorker>::Repeat(Many, &AWorker::Work);
	static inline const TBehaviorTree<AWorker> Hollow = TBehaviorTree<AWorker>::Selector(&AWorker::Bodiless);
	SIMULATE() void Think();
};

UCLASS()
class AIdler : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() AWorker* Boss = nullptr;
	SIMULATE() void Think();
};
