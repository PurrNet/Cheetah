// The mark itself, written wrong
#pragma once

#include "Simulated.h"
#include "Marks.generated.h"

UCLASS()
class ANone : public ASimulatedActor
{
	GENERATED_BODY()
	ON_CHANGED() void Nothing() {}
};

UCLASS()
class AWords : public ASimulatedActor
{
	GENERATED_BODY()
	UPROPERTY() int32 Hp = 0;
	ON_CHANGED(Hp, WithSender) void Sender() {}
};

UCLASS()
class ATwo : public ASimulatedActor
{
	GENERATED_BODY()
	UPROPERTY() int32 Hp = 0;
	ON(Spawned) ON_CHANGED(Hp) void Both() {}
};

UCLASS()
class AMatchs : public ASimulatedActor
{
	GENERATED_BODY()
	UPROPERTY() int32 Hp = 0;
	ON_CHANGED(Hp, Verified) void Confirmed() {}
};
