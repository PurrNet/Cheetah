#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class AOther : public ASimulatedActor
{
	GENERATED_BODY()
public:
	EBehaviorStatus Idle();
	SIMULATE() void Try();
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	EBehaviorStatus Fine();
	void Silent();
	EBehaviorStatus Takes(int32 Much);
	static EBehaviorStatus Shared();
	SIMULATE() EBehaviorStatus Marked();
	EBehaviorStatus Taken_Run();

	static inline const TBehaviorTree<AWrong> NoLeaf = TBehaviorTree<AWrong>::Selector(&AWrong::Missing);
	static inline const TBehaviorTree<AWrong> Others = TBehaviorTree<AWrong>::Selector(&AOther::Idle);
	static inline const TBehaviorTree<AWrong> Quiet = TBehaviorTree<AWrong>::Selector(&AWrong::Silent);
	static inline const TBehaviorTree<AWrong> Takes1 = TBehaviorTree<AWrong>::Selector(&AWrong::Takes);
	static inline const TBehaviorTree<AWrong> Static1 = TBehaviorTree<AWrong>::Selector(&AWrong::Shared);
	static inline const TBehaviorTree<AWrong> Marked1 = TBehaviorTree<AWrong>::Selector(&AWrong::Marked);
	static inline const TBehaviorTree<AWrong> Called = TBehaviorTree<AWrong>::Selector(Fine());
	static inline const TBehaviorTree<AWrong> Empty = TBehaviorTree<AWrong>::Sequence();
	static inline const TBehaviorTree<AWrong> Two = TBehaviorTree<AWrong>::Inverter(&AWrong::Fine, &AWrong::Fine);
	static inline const TBehaviorTree<AWrong> NoNumber = TBehaviorTree<AWrong>::Cooldown(&AWrong::Fine);
	static inline const TBehaviorTree<AWrong> NoTicks = TBehaviorTree<AWrong>::Wait();
	static inline const TBehaviorTree<AWrong> NoSuch = TBehaviorTree<AWrong>::Parallel(&AWrong::Fine);
	static inline const TBehaviorTree<AWrong> Mixed = TBehaviorTree<AWrong>::Selector(TBehaviorTree<AOther>::Wait(2));
	static inline const TBehaviorTree<AOther> NotMine = TBehaviorTree<AOther>::Selector(&AOther::Idle);
	static inline const TBehaviorTree<AWrong> Taken = &AWrong::Fine;
	static inline const TBehaviorTree<AWrong> None;
	TBehaviorTree<AWrong> Plain;
	UPROPERTY() TBehaviorTree<AWrong> Held;
};
