#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Crane.generated.h"

UCLASS()
class ALorry : public ASimulatedActor
{
	GENERATED_BODY()
};

// What's on an Actor with a scale below zero is turned the other way in the level, as a mirror shows it. The lorry faces
// 90 and is flipped along its X, so what's at 20 on it faces 70
UCLASS()
class ACrane : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<ALorry> Lorry;
	UPROPERTY() int32 Step = 0;

	void Say() const
	{
		const FVector Way = GetActorForwardVector();
		UE_LOG(LogTemp, Display, TEXT("%d: facing %.0f, %.0f on it, its way %.2f %.2f, scaled %.0f"), Step, GetActorRotation().Yaw, GetRootComponent()->GetRelativeRotation().Yaw, Way.X, Way.Y, GetActorScale3D().X);
	}

	SIMULATE() void Work()
	{
		Step++;
		if (Step == 1)
		{
			AttachToActor(Lorry, FAttachmentTransformRules::SnapToTargetIncludingScale);
			SetActorRelativeRotation(FRotator(0, 20, 0));
		}
		if (Step == 2) SetActorRotation(FRotator(0, 50, 0));
		if (Step == 3) AddActorWorldRotation(FRotator(0, 10, 0));
		if (Step == 4) AddActorLocalRotation(FRotator(0, 10, 0));
		if (Step == 5) DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		if (Step == 6) AttachToActor(Lorry, FAttachmentTransformRules::KeepWorldTransform);
	}

	SIMULATE() void Tell()
	{
		if (Step <= 6) Say();
	}
};

// The same of another Actor, asked from outside it
UCLASS()
class AWatcher : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<ACrane> Crane;

	SIMULATE() void Watch()
	{
		if (Crane->Step > 6) return;
		UE_LOG(LogTemp, Display, TEXT("%d: seen facing %.0f, scaled %.0f"), Crane->Step, Crane->GetActorRotation().Yaw, Crane->GetActorScale3D().X);
	}
};
