#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Parts.generated.h"

UENUM()
enum class EPart : uint8
{
	None, RelativeLocation, RelativeRotation, RelativeScale, RelativeTransform, RelativeBoth, WorldLocation, WorldRotation, WorldScale, WorldTransform, WorldBoth, WorldOffset, LocalOffset, RelativeOffset, WorldTurn, LocalTurn, RelativeTurn
};

// A part on a part of an Actor: what code reads of where it is, and each way to move it
UCLASS()
class AArm : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AArm()
	{
		SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
		Elbow = CreateDefaultSubobject<USceneComponent>(TEXT("Elbow"));
		Elbow->SetupAttachment(RootComponent);
		Elbow->SetRelativeLocationAndRotation(FVector(100, 0, 0), FRotator(0, 30, 0));
		Hand = CreateDefaultSubobject<USceneComponent>(TEXT("Hand"));
		Hand->SetupAttachment(Elbow);
		Hand->SetRelativeLocation(FVector(50, 0, 10));
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Elbow;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Hand;
	UPROPERTY(EditAnywhere) EPart Move = EPart::None;
	UPROPERTY(EditAnywhere) FRotator Spin = FRotator(0, 0, 0); // Of the whole
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() FVector HandAt = FVector(0, 0, 0);
	UPROPERTY() FRotator HandTurn = FRotator(0, 0, 0);
	UPROPERTY() FVector HandSize = FVector(0, 0, 0);
	UPROPERTY() FVector HandAhead = FVector(0, 0, 0);
	UPROPERTY() FVector HandOn = FVector(0, 0, 0);
	UPROPERTY() FRotator HandOnTurn = FRotator(0, 0, 0);
	UPROPERTY() FVector ElbowAt = FVector(0, 0, 0);
	UPROPERTY() FVector Reach = FVector(0, 0, 0);

	SIMULATE() void Go()
	{
		Ticks++;
		if (!Spin.IsZero()) AddActorLocalRotation(Spin * Match::DeltaTime());
		const FVector By = FVector(10, 20, 30);
		const FRotator Round = FRotator(10, 20, 30);
		if (Ticks == 3)
		{
			if (Move == EPart::RelativeLocation) Elbow->SetRelativeLocation(By);
			if (Move == EPart::RelativeRotation) Elbow->SetRelativeRotation(Round);
			if (Move == EPart::RelativeScale) Elbow->SetRelativeScale3D(FVector(2, 1, 0.5f));
			if (Move == EPart::RelativeTransform) Elbow->SetRelativeTransform(FTransform(Round, By, FVector(2, 1, 0.5f)));
			if (Move == EPart::RelativeBoth) Elbow->SetRelativeLocationAndRotation(By, Round);
			if (Move == EPart::WorldLocation) Elbow->SetWorldLocation(GetActorLocation() + By);
			if (Move == EPart::WorldRotation) Elbow->SetWorldRotation(Round);
			if (Move == EPart::WorldScale) Elbow->SetWorldScale3D(FVector(2, 1, 0.5f));
			if (Move == EPart::WorldTransform) Elbow->SetWorldTransform(FTransform(Round, GetActorLocation() + By, FVector(2, 1, 0.5f)));
			if (Move == EPart::WorldBoth) Elbow->SetWorldLocationAndRotation(GetActorLocation() + By, Round);
		}
		if (Move == EPart::WorldOffset) Elbow->AddWorldOffset(FVector(1, 2, 3));
		if (Move == EPart::LocalOffset) Elbow->AddLocalOffset(FVector(1, 2, 3));
		if (Move == EPart::RelativeOffset) Elbow->AddRelativeLocation(FVector(1, 2, 3));
		if (Move == EPart::WorldTurn) Elbow->AddWorldRotation(FRotator(1, 2, 3));
		if (Move == EPart::LocalTurn) Elbow->AddLocalRotation(FRotator(1, 2, 3));
		if (Move == EPart::RelativeTurn) Elbow->AddRelativeRotation(FRotator(1, 2, 3));
		HandAt = Hand->GetComponentLocation();
		HandTurn = Hand->GetComponentRotation();
		HandSize = Hand->GetComponentScale();
		HandAhead = Hand->GetForwardVector() * 100;
		HandOn = Hand->GetRelativeLocation();
		HandOnTurn = Hand->GetRelativeRotation();
		ElbowAt = Elbow->GetComponentLocation();
		Reach = Hand->GetComponentTransform().TransformPosition(FVector(10, 0, 0)) - HandAt;
	}
};
