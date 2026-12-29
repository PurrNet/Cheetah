// An Actor that changes another through a pointer that may be to itself: what it reads of its own component after that is
// what the component is by then, in its own line, in a method it calls, in a method called on the other and in one that is handed the other's to change
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Guard.generated.h"

UCLASS(meta = (BlueprintSpawnableComponent))
class UVital : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 10;
	void Hurt(int32 By);
};

UCLASS()
class AGuard : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AGuard();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UVital> Vital;
	UPROPERTY() TObjectPtr<AGuard> Foe;
	UPROPERTY() int32 Turn = 0;
	UPROPERTY() int32 Seen = 0;
	UPROPERTY() int32 Called = 0;
	UPROPERTY() int32 Copied = 0;
	UPROPERTY() int32 Taken = 0;
	UPROPERTY() int32 Struck = 0;

	SIMULATE() void March();
	SIMULATE(After = AGuard::March) void Say();
	int32 Left() const { return Vital->Hp; }
	void Take(UVital* From);
	void Strike(UVital* From);
};
