// What simulated code can't ask of an interface, each with what to write
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "UObject/Interface.h"
#include "UObject/ScriptInterface.h"
#include "Asks.generated.h"

UINTERFACE()
class UHurt : public UInterface
{
	GENERATED_BODY()
};

class IHurt
{
	GENERATED_BODY()

public:
	virtual void Hurt(int32 By) = 0;
	virtual int32 Left() const = 0;
	UFUNCTION(BlueprintNativeEvent) void Mend(int32 By);
	UFUNCTION(BlueprintNativeEvent) void Bless(); // Nobody has it
};

UINTERFACE()
class UWorn : public UInterface
{
	GENERATED_BODY()
};

class IWorn // Components alone have it
{
	GENERATED_BODY()

public:
	virtual int32 Slot() const = 0;
};

UINTERFACE()
class UListed : public UInterface
{
	GENERATED_BODY()
};

class IListed // A widget's, and no simulated class's
{
	GENERATED_BODY()

public:
	virtual void Row() = 0;
};

UCLASS()
class ATree : public ASimulatedActor, public IHurt
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Wood = 5;

	virtual void Hurt(int32 By) override { Wood -= By; }
	virtual int32 Left() const override { return IHurt::Left() + Wood; }
	virtual void Mend_Implementation(int32 By) override { Wood += By; }
};

UCLASS()
class UHat : public USimulatedComponent, public IWorn
{
	GENERATED_BODY()

public:
	virtual int32 Slot() const override { return 1; }
};

UCLASS()
class AFeller : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() TScriptInterface<IHurt> Next;
	UPROPERTY() TScriptInterface<IListed> List;
	UPROPERTY() TArray<AActor*> Found;
	UPROPERTY() ATree* Tree;
	UPROPERTY() UHat* Hat;
	UPROPERTY() int32 Count = 0;

	SIMULATE() void Work();
	SIMULATE() void Ask();
};
