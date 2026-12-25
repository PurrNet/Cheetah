#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Gate.generated.h"

// Falls, and says where it is
UCLASS()
class AFaller : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AFaller();
	UPROPERTY(EditAnywhere) FString Named;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Step();
};

// A bridge of two halves and an eye that sees who stands on it, each turned off and on by itself
UCLASS()
class ABridge : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ABridge();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Left;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UPrimitiveComponent>> Rights;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Eye;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Looks; // Which no simulated code names, so the match has nothing of it
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() TEnumAsByte<ECollisionEnabled::Type> Was = ECollisionEnabled::NoCollision;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Step();
	void Say(const TCHAR* When) const;
	ON(Touched) void Enter(const FTouched& Touch) { if (Touch.bSensor && Cast<AFaller>(Touch.Other)) UE_LOG(LogTemp, Display, TEXT("eye saw one at %d"), Ticks); }
	ON(Parted) void Leave(const FParted& Touch) { if (Touch.bSensor && Cast<AFaller>(Touch.Other)) UE_LOG(LogTemp, Display, TEXT("eye lost one at %d"), Ticks); }

	// What this machine shows of one is its own
	virtual void Tick(float DeltaTime) override { Looks->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
};

// Turns another's off, and a half of it by what it's handed
UCLASS()
class ASwitchman : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<ABridge> Bridge;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Pull();
	static void Turn(UPrimitiveComponent* What, bool bOn);
};

// Off in its constructor's prefab, and as it spawns: its second box is a Part, which is there after its first lines ran
UCLASS()
class ATrapdoor : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ATrapdoor();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Lid;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	ON(EarlySpawned) void Begins() { Lid->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
};
