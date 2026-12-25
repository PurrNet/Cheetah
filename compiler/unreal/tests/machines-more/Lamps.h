#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Lamps.generated.h"

UENUM()
enum class ELampMode : uint8 { Off = 1 << 1, On = 1 << 2, Blink = 1 << 3 };

// What Unreal's code often spells: ThisClass, this->, flag values; a machine never run; a field under it of its name
UCLASS()
class ALamp : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() ELampMode Mode = ELampMode::Off;
	UPROPERTY() ELampMode Spare = ELampMode::Off;
	UPROPERTY() int32 Lit = 0;

	SIMULATE() void Think();
	void Light();
	void Dim();
	VIEW_CALL() UFUNCTION() void Glow(ELampMode Now);          // a state's enter shows it: PurrDiction's ViewEnter
	VIEW_CALL(Verified) UFUNCTION() void Fade();                // its exit, once the server has it

	static inline const TStateMachine<ALamp, ELampMode> Machine = TStateMachine(&ThisClass::Mode)
		.State(ELampMode::On, &ThisClass::Light, nullptr, &ALamp::Dim)
		.State(ELampMode::Blink, nullptr, &ThisClass::Light);

	static inline const TStateMachine<ALamp, ELampMode> Idle = TStateMachine(&ALamp::Spare).State(ELampMode::On, &ALamp::Light);
};

UCLASS()
class AStreetLamp : public ALamp
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Idle = 0;

	SIMULATE() void Count();
};
