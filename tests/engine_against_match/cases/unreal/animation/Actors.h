#pragma once

#include "CoreMinimal.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "PurrAnimator.h"
#include "PurrCharacterMovement.h"
#include "Simulated.h"
#include "Actors.generated.h"

USTRUCT() struct FStruck : public FMatchEvent { GENERATED_BODY() };
USTRUCT() struct FStepped : public FMatchEvent { GENERATED_BODY() };
USTRUCT() struct FRested : public FMatchEvent { GENERATED_BODY() };

// Sets its Animation Blueprint's variables by the tick, and keeps where its bones are
UCLASS()
class AActs : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AActs()
	{
		SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
		Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
		Mesh->SetupAttachment(GetRootComponent());
		Mesh->SetRelativeLocationAndRotation(FVector(0, 0, -90), FRotator(0, -90, 0)); // As a Character's
		Animator = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Animator"));
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrAnimatorComponent> Animator;
	UPROPERTY(EditAnywhere) bool bTurns = false;
	UPROPERTY(EditAnywhere) bool bHurries = false;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() FVector Hand = FVector(0, 0, 0);
	UPROPERTY() FVector Foot = FVector(0, 0, 0);
	UPROPERTY() FVector Head = FVector(0, 0, 0);
	UPROPERTY() FRotator Arm = FRotator(0, 0, 0);
	UPROPERTY() int32 Strikes = 0;
	UPROPERTY() int32 Steps = 0;
	UPROPERTY() int32 Rests = 0;

	SIMULATE() void Act()
	{
		Ticks++;
		Animator->SetFloat(TEXT("Speed"), Ticks < 20 ? 0.0f : Ticks < 70 ? 150.0f : Ticks < 120 ? 300.0f : Ticks < 126 ? 0.0f : Ticks < 150 ? 220.0f : 0.0f);
		Animator->SetFloat(TEXT("Lean"), Ticks < 40 ? 0.0f : Ticks < 100 ? 0.5f : 1.0f);
		Animator->SetFloat(TEXT("Along"), (Ticks % 90) / 100.0f); // To 0.89 and back to 0
		Animator->SetInteger(TEXT("Stance"), Ticks < 30 ? 0 : Ticks < 80 ? 1 : Ticks < 130 ? 2 : 0);
		Animator->SetBool(TEXT("Strike"), Ticks == 50 || (Ticks >= 90 && Ticks < 95));
		if (bTurns) AddActorWorldRotation(FRotator(0, 2, 0));
		if (bHurries) Animator->SetPlayRate(Ticks < 60 ? 1.0f : 2.0f);
	}
	SIMULATE() void Look()
	{
		Hand = Animator->GetSocketLocation(TEXT("hand_r"));
		Foot = Animator->GetSocketLocation(TEXT("foot_l"));
		Head = Animator->GetSocketLocation(TEXT("head"));
		Arm = Animator->GetSocketRotation(TEXT("lowerarm_r"));
	}
	ON(Struck) void Hits(const FStruck& By) { Strikes++; }
	ON(Stepped) void Steps1(const FStepped& By) { Steps++; }
	ON(Rested) void Rest(const FRested& By) { Rests++; }
};

// One whose hip has a box that's asked from three sides how large it is
UCLASS()
class AGrows : public AActs
{
	GENERATED_BODY()
public:
	UPROPERTY() float Ahead = 0;
	UPROPERTY() float Beside = 0;
	UPROPERTY() float Above = 0;
	SIMULATE() void Measure()
	{
		const FVector Hip = Animator->GetSocketLocation(TEXT("pelvis"));
		Ahead = Out(Hip, FVector(300, 0, 0));
		Beside = Out(Hip, FVector(0, 300, 0));
		Above = Out(Hip, FVector(0, 0, 300));
	}
	float Out(FVector From, FVector By)
	{
		FHitResult Hit;
		return Match::LineTrace(Hit, From + By, From) ? 300 - Hit.Distance : 0;
	}
};

// One that its state's name is asked of
UCLASS()
class AActsByName : public AActs
{
	GENERATED_BODY()
public:
	UPROPERTY() FString State;
	SIMULATE() void Name() { State = Animator->GetCurrentStateName(); }
};

// A character that its animations move
UCLASS()
class AStrides : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AStrides()
	{
		Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
		Capsule->InitCapsuleSize(34, 90);
		Capsule->SetCollisionProfileName(TEXT("Pawn"));
		SetRootComponent(Capsule);
		Movement = CreateDefaultSubobject<UPurrCharacterMovement>(TEXT("Movement"));
		Skin = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Skin"));
		Skin->SetupAttachment(GetRootComponent());
		Skin->SetRelativeLocationAndRotation(FVector(0, 0, -90), FRotator(0, -90, 0));
		Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Animator = CreateDefaultSubobject<UPurrAnimatorComponent>(TEXT("Animator"));
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Capsule;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Skin;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrAnimatorComponent> Animator;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() FVector Hand = FVector(0, 0, 0);

	SIMULATE() void Act()
	{
		Ticks++;
		Animator->SetFloat(TEXT("Speed"), Ticks < 30 ? 0.0f : Ticks < 90 ? 300.0f : 0.0f);
	}
	SIMULATE() void Look() { Hand = Animator->GetSocketLocation(TEXT("hand_r")); }
};
