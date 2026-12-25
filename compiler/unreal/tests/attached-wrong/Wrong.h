#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Wrong.generated.h"

UCLASS()
class ASeat : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() TArray<int32> Numbers;
	UPROPERTY() bool bFar = false;
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<ASeat> Seat;
	UPROPERTY() FVector To;

	SIMULATE() void Moves()
	{
		FHitResult Hit;
		SetActorLocation(To, true);
		SetActorLocation(To, false, &Hit);
		SetActorLocation(To, false, nullptr, ETeleportType::ResetPhysics);
		SetActorLocationAndRotation(To, FRotator::ZeroRotator, true, &Hit);
		Seat->AddActorWorldOffset(To, Seat->bFar);
		SetActorRelativeScale3D(To, true);
		TeleportTo(To, FRotator::ZeroRotator, true);
		GetRootComponent()->SetRelativeLocation(To);
		RootComponent->GetComponentLocation();
	}

	SIMULATE() void Attaches()
	{
		AttachToActor(Seat);
		AttachToActor(Seat, FAttachmentTransformRules::KeepRelativeTransform, TEXT("hand_r"));
		AttachToActor(Seat, FAttachmentTransformRules::KeepWorld);
		AttachToActor(Seat, FAttachmentTransformRules(EAttachmentRule::Keep, true));
		AttachToActor(nullptr, FAttachmentTransformRules::KeepWorldTransform);
		AttachToActor(Seat->Body, FAttachmentTransformRules::KeepWorldTransform);
		AttachToActor(To, FAttachmentTransformRules::KeepWorldTransform);
		AttachToComponent(Seat->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
		DetachFromActor(FAttachmentTransformRules::KeepWorldTransform);
		DetachFromActor();
		DetachRootComponentFromParent();
		Seat->GetAttachedActors(Seat->Numbers);
		TArray<ASeat*> On;
		Seat->GetAttachedActors(On, Seat->bFar);
		ASeat* Made = Match::Spawn<ASeat>(To);
		Seat->SetActorLocation(To);
		Made->AttachToActor(Seat, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	}

	SIMULATE() void InTurn()
	{
		if (Seat->bFar)
		{
			AttachToActor(Seat, FAttachmentTransformRules::KeepRelativeTransform);
			SetActorRelativeLocation(To);
			AddActorLocalRotation(FRotator(0, 10, 0));
			SetActorLocation(To);
			To = GetActorLocation();
		}
		else
		{
			AttachToActor(Seat, FAttachmentTransformRules::KeepWorldTransform);
			SetActorLocation(To);
			SetActorRelativeLocation(To);
			To = GetRootComponent()->GetRelativeLocation();
		}
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		AttachToActor(Seat, FAttachmentTransformRules::SnapToTargetIncludingScale);
		Seat->SetActorLocation(To);
	}
};
