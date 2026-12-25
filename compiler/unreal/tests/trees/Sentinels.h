#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Sentinels.generated.h"

// What it does each tick: stands still while stunned, chases what it sees, and else walks its round, with a rest after each
UCLASS()
class ASentinel : public ASimulatedActor
{
	GENERATED_BODY()

public:
	static constexpr int32 Rest = 3;

	UPROPERTY() int32 StunnedFor = 0;
	UPROPERTY() bool bSees = false;
	UPROPERTY() int32 Steps = 0;
	UPROPERTY() float Speed = 0;

	EBehaviorStatus HandleStunned();
	EBehaviorStatus See() const { return bSees ? EBehaviorStatus::Success : EBehaviorStatus::Failure; }
	EBehaviorStatus Chase();
	virtual EBehaviorStatus Patrol(); // Each class's own, as anywhere

	static inline const TBehaviorTree<ASentinel> Brain = TBehaviorTree<ASentinel>::Selector(
		&ASentinel::HandleStunned,
		TBehaviorTree<ASentinel>::Sequence(&ASentinel::See, &ASentinel::Chase),
		TBehaviorTree<ASentinel>::Cooldown(Rest, &ASentinel::Patrol));

	SIMULATE() void Think();
};

// With a second tree of its own, whose leaves are its base's too
UCLASS()
class ALookout : public ASentinel
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Shouts = 0;
	UPROPERTY() EBehaviorStatus Said = EBehaviorStatus::Running;

	virtual EBehaviorStatus Patrol() override;
	EBehaviorStatus Shout();

	static inline const TBehaviorTree<ALookout> Orders = TBehaviorTree<ALookout>::Sequence(
		TBehaviorTree<ALookout>::Inverter(&ASentinel::See),
		TBehaviorTree<ALookout>::Repeat(2, &ThisClass::Shout),
		TBehaviorTree<ALookout>::Wait(2),
		TBehaviorTree<ALookout>::Succeeder(&ALookout::See));

	SIMULATE(After = ASentinel::Think) void Command();
};

// Rung, everyone's round starts over
UCLASS()
class AGong : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Ticks = 0;
	SIMULATE(After = ALookout::Command) void Ring();
};
