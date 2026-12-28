// Actors the match attaches to others, as Unreal has them: PurrAttachedTest.cpp
#pragma once

#include "Engine/TargetPoint.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "PurrAttachedTest.generated.h"

class AFerry;

USTRUCT()
struct FStopAt
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere) TObjectPtr<AActor> At;
	UPROPERTY(EditAnywhere) int32 Waits = 0;
};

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
		if (!First) return;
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

	// Actors whose class isn't simulated: PurrPlainsTest.cpp
	UPROPERTY(EditAnywhere) TObjectPtr<ATargetPoint> Hook;
	UPROPERTY(EditAnywhere) TObjectPtr<AActor> Lift;
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<AActor>> Path;
	UPROPERTY(EditAnywhere) FStopAt Stop;
	UPROPERTY(EditAnywhere) TObjectPtr<AActor> Lamp; // This machine's: no simulated code names it

	UPROPERTY() int32 Steps = 0;
	UPROPERTY() FVector Hooked = FVector::ZeroVector;
	UPROPERTY() FVector Lifted = FVector::ZeroVector;
	UPROPERTY() double Along = 0;
	UPROPERTY() FVector Stops = FVector::ZeroVector;
	UPROPERTY() bool bTagged = false;
	UPROPERTY() bool bHitFirst = false;
	UPROPERTY() bool bHitWhereItWas = false;
	UPROPERTY() bool bHitWhereItIs = false;
	UPROPERTY() bool bLoadFirst = false; // What's attached to it, which nothing points at
	UPROPERTY() bool bLoadWhereItWas = false;
	UPROPERTY() bool bLoadWhereItIs = false;
	UPROPERTY() bool bSimulated = false;
	UPROPERTY() int32 Left = 0;
	UPROPERTY() TObjectPtr<AActor> Told;

	SIMULATE() void Work()
	{
		if (!Hook) return;
		Steps++;
		if (Steps == 1)
		{
			Hooked = Hook->GetActorLocation();
			for (AActor* One : Path) Along += One->GetActorLocation().X;
			Stops = Stop.At->GetActorLocation() * Stop.Waits;
			bTagged = Lift->ActorHasTag(TEXT("Lifts")) && !Hook->ActorHasTag(TEXT("Lifts"));
			bSimulated = Cast<ASimulatedActor>(Lift) != nullptr || Cast<ASimulatedActor>(this) == nullptr;
		}
		if (Steps == 3)
		{
			bHitFirst = Hits(FVector(1000, 0, 0));
			bLoadFirst = Meets(FVector(1000, 0, 200));
		}
		if (Steps > 3 && Steps <= 23) Lift->AddActorWorldOffset(FVector(0, 0, 20));
		if (Steps == 23) Lift->SetActorRotation(FRotator(0, 90, 0));
		if (Steps == 26)
		{
			bHitWhereItWas = Hits(FVector(1000, 0, 0));
			bHitWhereItIs = Hits(FVector(1000, 0, 400));
			bLoadWhereItWas = Meets(FVector(1000, 0, 200));
			bLoadWhereItIs = Meets(FVector(1000, 0, 600));
		}
		if (Steps == 28) AttachToActor(Lift, FAttachmentTransformRules::KeepWorldTransform);
		if (Steps == 30) Lift->AddActorWorldOffset(FVector(0, 100, 0));
		if (Steps == 40) DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		if (Steps == 41) Hook->AttachToActor(this, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		if (Steps == 45) Path[1]->Destroy();
		if (Steps == 46) Left = IsValid(Path[0]) + IsValid(Path[1]) * 10;
		Lifted = Lift->GetActorLocation();
	}

	bool Hits(const FVector& At)
	{
		FHitResult Hit;
		return Match::LineTrace(Hit, At + FVector(0, -300, 0), At + FVector(0, 300, 0)) && Hit.GetActor() == Lift;
	}

	bool Meets(const FVector& At)
	{
		FHitResult Hit;
		return Match::LineTrace(Hit, At + FVector(0, -300, 0), At + FVector(0, 300, 0));
	}

	COMMAND(WithSender) void Tell(FPlayerID Sender, AActor* Of) { Told = Of; }
};
