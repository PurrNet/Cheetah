#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Meeting.generated.h"

// Writes down whom it began and ceased to overlap, and hit
UCLASS()
class ANoted : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) int32 Number = 0;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Touches = 0;
	UPROPERTY() int32 Parts = 0;
	UPROPERTY() int32 Hits = 0;
	UPROPERTY() bool bHit = false; // How often depends on how it bounces
	UPROPERTY() FString Story = TEXT("");
	UPROPERTY() FVector HitAt = FVector(0, 0, 0);
	UPROPERTY() FVector HitWay = FVector(0, 0, 0);

	int32 NumberOf(const AActor* Other) const
	{
		const ANoted* Is = Cast<ANoted>(Other);
		return Is ? Is->Number : 0;
	}
	SIMULATE() void Count() { Ticks++; }
	// The match says too when two that block each other touch, which Unreal has no event for
	ON(Touched) void Enter(const FTouched& By)
	{
		if (!By.bSensor) return;
		Touches++;
		Story += FString::Printf(TEXT(" +%d"), NumberOf(By.Other));
	}
	ON(Parted) void Leave(const FParted& By)
	{
		if (!By.bSensor) return;
		Parts++;
		Story += FString::Printf(TEXT(" -%d"), NumberOf(By.Other));
	}
	ON(Hit) void Struck(const FHit& By)
	{
		Hits++;
		bHit = true;
		HitAt = By.ImpactPoint;
		HitWay = By.ImpactNormal * 100;
	}
};

UENUM()
enum class EChange : uint8
{
	None, EnabledNone, EnabledQuery, EnabledPhysics, EnabledAll, ActorOff, ActorOffAndOn, IgnoreStatic, OverlapStatic, IgnoreAll, BecomePawn, ProfileNone, ProfileOverlap, Larger, Smaller, Destroy, Away, Speed
};

// A body that falls, and what is changed of it at a tick
UCLASS()
class ANotedBox : public ANoted
{
	GENERATED_BODY()
public:
	ANotedBox()
	{
		Shape = CreateDefaultSubobject<UBoxComponent>(TEXT("Shape"));
		Shape->InitBoxExtent(FVector(30, 30, 30));
		Shape->SetCollisionProfileName(TEXT("PhysicsActor"));
		SetRootComponent(Shape);
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
		Body->Mass = 10;
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Shape;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) EChange Change = EChange::None;
	UPROPERTY(EditAnywhere) int32 ChangeAt = 60;
	UPROPERTY(EditAnywhere) FVector Speed = FVector(0, 0, 0);

	ON(Spawned) void Throw() { Body->SetPhysicsLinearVelocity(Speed); }
	SIMULATE() void Go()
	{
		if (Ticks == ChangeAt + 30 && Change == EChange::ActorOffAndOn) SetActorEnableCollision(true);
		if (Ticks != ChangeAt) return;
		if (Change == EChange::EnabledNone) Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (Change == EChange::EnabledQuery) Shape->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		if (Change == EChange::EnabledPhysics) Shape->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		if (Change == EChange::EnabledAll) Shape->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		if (Change == EChange::ActorOff || Change == EChange::ActorOffAndOn) SetActorEnableCollision(false);
		if (Change == EChange::IgnoreStatic) Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Ignore);
		if (Change == EChange::OverlapStatic) Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Overlap);
		if (Change == EChange::IgnoreAll) Body->SetCollisionResponseToAllChannels(ECR_Ignore);
		if (Change == EChange::BecomePawn) Body->SetCollisionObjectType(ECC_Pawn);
		if (Change == EChange::Larger) Shape->SetBoxExtent(FVector(60, 60, 60));
		if (Change == EChange::Smaller) Shape->SetBoxExtent(FVector(30, 30, 10));
		if (Change == EChange::Destroy) Destroy();
		if (Change == EChange::Away) SetActorLocation(GetActorLocation() + FVector(0, 1000, 0), false, nullptr, ETeleportType::TeleportPhysics);
		if (Change == EChange::Speed) Body->SetPhysicsLinearVelocity(FVector(400, 0, 0));
	}
};

// Overlaps what comes by, and may go itself
UCLASS()
class AZone : public ANoted
{
	GENERATED_BODY()
public:
	AZone()
	{
		Shape = CreateDefaultSubobject<UBoxComponent>(TEXT("Shape"));
		Shape->InitBoxExtent(FVector(100, 100, 50));
		Shape->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
		SetRootComponent(Shape);
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Shape;
	UPROPERTY(EditAnywhere) FVector Speed = FVector(0, 0, 0);
	UPROPERTY(EditAnywhere) int32 GoneAt = -1;
	UPROPERTY(EditAnywhere) int32 OffAt = -1;
	UPROPERTY(EditAnywhere) int32 GrowAt = -1;
	UPROPERTY(EditAnywhere) int32 DeafAt = -1;
	UPROPERTY(EditAnywhere) int32 HearsAt = -1;
	UPROPERTY() int32 In = 0; // Whom Unreal says are in it

	SIMULATE() void Go()
	{
		if (!Speed.IsZero()) AddActorWorldOffset(Speed * Match::DeltaTime());
		if (Ticks == OffAt) SetActorEnableCollision(false);
		if (Ticks == GrowAt) Shape->SetBoxExtent(FVector(300, 300, 50));
		if (Ticks == DeafAt || Ticks == HearsAt) Shape->SetGenerateOverlapEvents(Ticks == HearsAt);
		if (Ticks == GoneAt) Destroy();
	}
};

// Two zones of one Actor, which hears of each other Actor once
UCLASS()
class ATwoZones : public AZone
{
	GENERATED_BODY()
public:
	ATwoZones()
	{
		Second = CreateDefaultSubobject<USphereComponent>(TEXT("Second"));
		Second->InitSphereRadius(80);
		Second->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
		Second->SetupAttachment(Shape);
		Second->SetRelativeLocation(FVector(0, 0, -100));
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Second;
};

// A body of several shapes
UCLASS()
class AHammer : public ANoted
{
	GENERATED_BODY()
public:
	AHammer()
	{
		Shaft = CreateDefaultSubobject<UBoxComponent>(TEXT("Shaft"));
		Shaft->InitBoxExtent(FVector(100, 10, 10));
		Shaft->SetCollisionProfileName(TEXT("PhysicsActor"));
		SetRootComponent(Shaft);
		Head = CreateDefaultSubobject<UBoxComponent>(TEXT("Head"));
		Head->InitBoxExtent(FVector(20, 60, 20));
		Head->SetCollisionProfileName(TEXT("PhysicsActor"));
		Head->SetupAttachment(Shaft);
		Head->SetRelativeLocation(FVector(90, 0, 0));
		Knob = CreateDefaultSubobject<USphereComponent>(TEXT("Knob"));
		Knob->InitSphereRadius(20);
		Knob->SetCollisionProfileName(TEXT("PhysicsActor"));
		Knob->SetupAttachment(Shaft);
		Knob->SetRelativeLocation(FVector(-100, 0, 0));
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Shaft;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Head;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Knob;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) FVector Spin = FVector(0, 0, 0);
	UPROPERTY() float Weighs = 0;
	UPROPERTY() FVector Middle = FVector(0, 0, 0);
	ON(Spawned) void Throw() { Body->SetPhysicsAngularVelocityInDegrees(Spin); }
	SIMULATE() void Know()
	{
		Weighs = Body->GetMass();
		Middle = Body->GetCenterOfMass();
	}
};

// A body whose shapes are a mesh's
UCLASS()
class ANotedMesh : public ANoted
{
	GENERATED_BODY()
public:
	ANotedMesh()
	{
		Shape = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shape"));
		Shape->SetCollisionProfileName(TEXT("PhysicsActor"));
		SetRootComponent(Shape);
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Shape;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() float Weighs = 0;
	UPROPERTY() FVector Middle = FVector(0, 0, 0);
	SIMULATE() void Know()
	{
		Weighs = Body->GetMass();
		Middle = Body->GetCenterOfMass();
	}
};

// A round body whose shape's size code changes
UCLASS()
class ANotedBall : public ANoted
{
	GENERATED_BODY()
public:
	ANotedBall()
	{
		Shape = CreateDefaultSubobject<USphereComponent>(TEXT("Shape"));
		Shape->InitSphereRadius(30);
		Shape->SetCollisionProfileName(TEXT("PhysicsActor"));
		SetRootComponent(Shape);
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
		Body->Mass = 10;
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Shape;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) float Becomes = 0;
	SIMULATE() void Go() { if (Becomes > 0 && Ticks == 60) Shape->SetSphereRadius(Becomes); }
};

UCLASS()
class ANotedPill : public ANoted
{
	GENERATED_BODY()
public:
	ANotedPill()
	{
		Shape = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Shape"));
		Shape->InitCapsuleSize(30, 60);
		Shape->SetCollisionProfileName(TEXT("PhysicsActor"));
		SetRootComponent(Shape);
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
		Body->Mass = 10;
		Body->bLockXRotation = Body->bLockYRotation = true;
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Shape;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) int32 How = 0;
	SIMULATE() void Go()
	{
		if (Ticks != 60) return;
		if (How == 1) Shape->SetCapsuleSize(20, 100);
		if (How == 2) Shape->SetCapsuleHalfHeight(30);
		if (How == 3) Shape->SetCapsuleRadius(60);
	}
};
