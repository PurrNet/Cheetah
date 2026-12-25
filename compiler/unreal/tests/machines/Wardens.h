#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wardens.generated.h"

UENUM()
enum class EWardenMode : uint8 { Patrol, Chase, Attack };

UENUM()
enum class EWardenMood : uint8 { Calm, Angry };

// Two machines on one class: each state's methods in order, a restart, the ticks in a state, a state with only an enter
UCLASS()
class AWarden : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() EWardenMode Mode = EWardenMode::Patrol;
	UPROPERTY() EWardenMood Mood = EWardenMood::Calm;
	UPROPERTY() int32 Steps = 0;
	UPROPERTY() int32 Swings = 0;
	UPROPERTY() float Speed = 0;

	SIMULATE() void Think();

	void Patrol();
	void Shout();
	void Chase();
	void Calm();
	void Swing();
	void Fume();

	static inline const TStateMachine<AWarden, EWardenMode> Machine = TStateMachine(&AWarden::Mode)
		.State(EWardenMode::Patrol, nullptr, &AWarden::Patrol)
		.State(EWardenMode::Chase, &AWarden::Shout, &AWarden::Chase, &AWarden::Calm)
		.State(EWardenMode::Attack, nullptr, &AWarden::Swing);

	static inline const TStateMachine<AWarden, EWardenMood> Temper = TStateMachine(&AWarden::Mood)
		.State(EWardenMood::Angry, &AWarden::Fume);
};
