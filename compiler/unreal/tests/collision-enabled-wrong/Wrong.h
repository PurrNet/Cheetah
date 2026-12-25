#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Wrong.generated.h"

UCLASS()
class UOwnBox : public UBoxComponent
{
	GENERATED_BODY()
};

USTRUCT()
struct FOpened : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() UPrimitiveComponent* Which = nullptr;
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) UPurrBodyComponent* Body;
	UPROPERTY(VisibleAnywhere) UBoxComponent* Shield;
	UPROPERTY(VisibleAnywhere) UOwnBox* Own;
	UPROPERTY() AWrong* Other;
	UPROPERTY() int32 Hp = 0;

	COMMAND(WithOwnership) void Open(UPrimitiveComponent* Which) { Hp = 0; }
	ON(Opened) void Heard(const FOpened& Of) { Hp = 0; }
	VIEW_CALL() UFUNCTION() void Shows(UPrimitiveComponent* Which) {}
	ON_CHANGED(Shield) void Swapped() {}
	SIMULATE() void Calls();
	SIMULATE() void Holds();
	SIMULATE() void Finds();
};
