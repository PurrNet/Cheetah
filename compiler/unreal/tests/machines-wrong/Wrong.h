#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UENUM()
enum class EMode : uint8 { Idle, Walk, Run = 1 };

// Each machine is wrong once
UCLASS()
class ABase : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() EMode Mode = EMode::Idle;
	UPROPERTY() int32 Count = 0;

	SIMULATE() void Think();
	void Rest();
};

UCLASS()
class AWrong : public ABase
{
	GENERATED_BODY()
public:
	UPROPERTY() EMode Own = EMode::Idle;
	UPROPERTY() int32 Steps = 0;

	SIMULATE() void Step();
	SIMULATE() void Marked();
	void Walk();
	void Takes(int32 By);
	int32 Gives();
	virtual void Turn();
	void Machine_Run();

	TStateMachine<AWrong, EMode> Held = TStateMachine(&AWrong::Own);
	static inline const TStateMachine<AWrong, EMode> Inherited = TStateMachine(&AWrong::Mode).State(EMode::Idle, nullptr, &AWrong::Walk);
	static inline const TStateMachine<AWrong, EMode> Counted = TStateMachine(&AWrong::Steps).State(EMode::Idle, nullptr, &AWrong::Walk);
	static inline const TStateMachine<AWrong, EMode> Twice = TStateMachine(&AWrong::Own).State(EMode::Idle).State(EMode::Idle);
	static inline const TStateMachine<AWrong, EMode> Same = TStateMachine(&AWrong::Own).State(EMode::Walk).State(EMode::Run);
	static inline const TStateMachine<AWrong, EMode> Base = TStateMachine(&AWrong::Own).State(EMode::Idle, &AWrong::Rest);
	static inline const TStateMachine<AWrong, EMode> Taking = TStateMachine(&AWrong::Own).State(EMode::Idle, &AWrong::Takes);
	static inline const TStateMachine<AWrong, EMode> Giving = TStateMachine(&AWrong::Own).State(EMode::Idle, &AWrong::Gives);
	static inline const TStateMachine<AWrong, EMode> Virtual = TStateMachine(&AWrong::Own).State(EMode::Idle, &AWrong::Turn);
	static inline const TStateMachine<AWrong, EMode> Mark = TStateMachine(&AWrong::Own).State(EMode::Idle, &AWrong::Marked);
	static inline const TStateMachine<AWrong, EMode> Machine = TStateMachine(&AWrong::Own).State(EMode::Idle, nullptr, &AWrong::Walk);
	static inline const TStateMachine<AWrong, EMode> Empty = TStateMachine(&AWrong::Own);
	static inline const TStateMachine<AWrong, EMode> Missing = TStateMachine(&AWrong::Own).State(EMode::Idle, &AWrong::Nowhere);
	static inline const TStateMachine<AWrong, EMode> NotState = TStateMachine(&AWrong::Own).State(3);
	static inline const TStateMachine<AWrong, EMode> Open = TStateMachine(&AWrong::Own).State(EMode::Idle, nullptr, &AWrong::Walk
};
