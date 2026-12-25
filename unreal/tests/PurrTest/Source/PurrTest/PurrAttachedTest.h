// Actors the match attaches to others, as Unreal has them: PurrAttachedTest.cpp
#pragma once

#include "PurrBody.h"
#include "Simulated.h"
#include "PurrAttachedTest.generated.h"

class AFerry;

UCLASS()
class AFreight : public ASimulatedActor
{
	GENERATED_BODY()

public:
	AFreight();

	UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ferry") TObjectPtr<AFerry> Boat;
	UPROPERTY() FVector Where = FVector::ZeroVector; // In the match, as each tick ends

	TWeakObjectPtr<AActor> BeganOn; // This machine's: what it was on as it began to play
	virtual void BeginPlay() override;

	SIMULATE(After = Stages::Tick) void Look() { Where = GetActorLocation(); }
};

UCLASS()
class AFerry : public ASimulatedActor
{
	GENERATED_BODY()

public:
	AFerry();

	UPROPERTY(EditAnywhere) TObjectPtr<AFreight> First; // On it in the level
	UPROPERTY() TObjectPtr<AFreight> Made;
	UPROPERTY() TObjectPtr<AFreight> OnMade;
	UPROPERTY() int32 Ticks = 0;

	SIMULATE() void Sail()
	{
		Ticks++;
		if (Ticks <= 60)
		{
			AddActorWorldOffset(FVector(10, 0, 0));
			AddActorWorldRotation(FRotator(0, 3, 0));
		}
		if (Ticks == 20) First->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		if (Ticks == 30) Made = Loaded(this, FVector(0, 0, 50));
		if (Ticks == 31) OnMade = Loaded(Made, FVector(0, 0, 70)); // Shown in the frame that shows the one it's on
		if (Ticks == 50) First->AttachToActor(OnMade, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	}

	AFreight* Loaded(ASimulatedActor* On, const FVector& At)
	{
		AFreight* One = Match::Spawn<AFreight>(At);
		One->AttachToActor(On, FAttachmentTransformRules::KeepRelativeTransform);
		return One;
	}
};
