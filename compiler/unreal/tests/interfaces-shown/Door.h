// This machine's own code changes nothing of the match's through an interface
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "UObject/Interface.h"
#include "UObject/ScriptInterface.h"
#include "Door.generated.h"

UINTERFACE()
class UOpens : public UInterface
{
	GENERATED_BODY()
};

class IOpens
{
	GENERATED_BODY()

public:
	virtual void Open() = 0;
	virtual bool IsOpen() const = 0;
	UFUNCTION(BlueprintNativeEvent) void Shut();
	UFUNCTION(BlueprintNativeEvent) void Knock(int32 Times); // The match never calls it
	UFUNCTION(BlueprintNativeEvent) int32 Locks() const;
};

UCLASS()
class ADoor : public ASimulatedActor, public IOpens
{
	GENERATED_BODY()

public:
	UPROPERTY() bool bOpen = false;
	UPROPERTY() int32 Knocks = 0;

	virtual void Open() override { bOpen = true; }
	virtual bool IsOpen() const override { return bOpen; }
	virtual void Shut_Implementation() override { bOpen = false; }
	virtual void Knock_Implementation(int32 Times) override { Knocks += Times; }
	virtual int32 Locks_Implementation() const override { return 2; }
};

UCLASS()
class AKey : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() TScriptInterface<IOpens> Lock;

	int32 Shown = 0;

	SIMULATE() void Turn() { if (Match::Tick() == 9 && Lock) { Lock->Open(); IOpens::Execute_Shut(Lock.GetObject()); } }
	virtual void Tick(float DeltaSeconds) override;
	void Try(IOpens* What);
};
