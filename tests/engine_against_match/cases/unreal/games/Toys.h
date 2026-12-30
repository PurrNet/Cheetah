#pragma once

#include "CoreMinimal.h"
#include "Curves/CurveFloat.h"
#include "Shapes.h"
#include "TimerManager.h"
#include "Toys.generated.h"

// Small pieces of games, as someone writes them for Unreal without a thought of Cheetah

UCLASS()
class ATargetDummy : public ACrate
{
	GENERATED_BODY()
public:
	ATargetDummy() { Body->Type = EPurrBodyType::Kinematic; }
	UPROPERTY(EditAnywhere) float Health = 100;
	UPROPERTY(EditAnywhere) FVector ComesBackAt = FVector(0, 0, 0);
	UPROPERTY() int32 Hits = 0;
	UPROPERTY() int32 Deaths = 0;
	UPROPERTY() bool bAway = false;
	UPROPERTY() FTimerHandle Back;

	void Hurt(float Damage)
	{
		if (bAway) return;
		Hits++;
		Health -= Damage;
		if (Health > 0) return;
		Deaths++;
		bAway = true;
		SetActorEnableCollision(false);
		GetWorldTimerManager().SetTimer(Back, this, &ATargetDummy::ComeBack, 0.5f, false);
	}
	void ComeBack()
	{
		bAway = false;
		Health = 100;
		SetActorLocation(ComesBackAt);
		SetActorEnableCollision(true);
	}
};

// Flies on by itself, and hurts the first it meets
UCLASS()
class AShell : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AShell()
	{
		SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
		InitialLifeSpan = 2;
	}
	UPROPERTY() FVector Velocity = FVector(0, 0, 0);
	UPROPERTY() TObjectPtr<AActor> By;
	UPROPERTY() float Damage = 30;
	UPROPERTY(EditAnywhere) float Drop = 0;

	SIMULATE() void Fly()
	{
		Velocity.Z -= Drop * Match::DeltaTime();
		const FVector From = GetActorLocation(), To = From + Velocity * Match::DeltaTime();
		FHitResult Hit;
		if (Match::LineTrace(Hit, From, To, By))
		{
			if (ATargetDummy* Of = Cast<ATargetDummy>(Hit.GetActor())) Of->Hurt(Damage);
			Destroy();
			return;
		}
		SetActorLocationAndRotation(To, Velocity.Rotation());
	}
};

// Turns to its target, at so many degrees a second, and shoots when it looks at it
UCLASS()
class ATurret : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ATurret()
	{
		SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
		Muzzle = CreateDefaultSubobject<USceneComponent>(TEXT("Muzzle"));
		Muzzle->SetupAttachment(GetRootComponent());
		Muzzle->SetRelativeLocation(FVector(100, 0, 20));
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Muzzle;
	UPROPERTY(EditAnywhere) TObjectPtr<ATargetDummy> Target;
	UPROPERTY(EditAnywhere) float TurnRate = 90;
	UPROPERTY(EditAnywhere) float Every = 0.25f;
	UPROPERTY() float Waits = 0;
	UPROPERTY() int32 Shots = 0;
	UPROPERTY() float Off = 0;

	SIMULATE() void Aim()
	{
		Waits -= Match::DeltaTime();
		if (!Target || Target->bAway) return;
		const FRotator Wanted = (Target->GetActorLocation() - GetActorLocation()).Rotation();
		SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Wanted, Match::DeltaTime(), TurnRate));
		Off = (Wanted - GetActorRotation()).GetNormalized().Yaw;
		if (FMath::Abs(Off) > 2 || Waits > 0) return;
		Waits = Every;
		Shots++;
		AShell* Made = Match::Spawn<AShell>(Muzzle->GetComponentLocation(), GetActorRotation());
		Made->Velocity = GetActorForwardVector() * 3000;
		Made->By = this;
	}
};

// Is had by who touches it, once
UCLASS()
class ACoin : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ACoin()
	{
		Shape = CreateDefaultSubobject<USphereComponent>(TEXT("Shape"));
		Shape->InitSphereRadius(40);
		Shape->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
		SetRootComponent(Shape);
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Shape;
	UPROPERTY(EditAnywhere) int32 Worth = 1;
	SIMULATE() void Spin() { AddActorLocalRotation(FRotator(0, 180 * Match::DeltaTime(), 0)); }
};

// Goes from post to post and has the coins on its way
UCLASS()
class AGuard : public ACrate
{
	GENERATED_BODY()
public:
	AGuard() { Body->Type = EPurrBodyType::Kinematic; }
	UPROPERTY(EditAnywhere) TArray<FVector> Posts;
	UPROPERTY(EditAnywhere) float Speed = 400;
	UPROPERTY(EditAnywhere) int32 Rests = 10;
	UPROPERTY() int32 Next = 0;
	UPROPERTY() int32 Resting = 0;
	UPROPERTY() int32 Purse = 0;
	UPROPERTY() int32 Rounds = 0;

	SIMULATE() void Patrol()
	{
		if (Posts.Num() == 0) return;
		if (Resting > 0) { Resting--; return; }
		const FVector To = Posts[Next];
		SetActorLocation(FMath::VInterpConstantTo(GetActorLocation(), To, Match::DeltaTime(), Speed));
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), (To - GetActorLocation()).Rotation(), Match::DeltaTime(), 5));
		if (FVector::Dist(GetActorLocation(), To) > 1) return;
		Next = (Next + 1) % Posts.Num();
		if (Next == 0) Rounds++;
		Resting = Rests;
	}
	ON(Touched) void Take(const FTouched& By)
	{
		if (ACoin* Is = Cast<ACoin>(By.Other))
		{
			Purse += Is->Worth;
			Is->Destroy();
		}
	}
};

// Opens by a curve as something is before it, and shuts again
UCLASS()
class ASlidingDoor : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ASlidingDoor()
	{
		Zone = CreateDefaultSubobject<UBoxComponent>(TEXT("Zone"));
		Zone->InitBoxExtent(FVector(200, 150, 100));
		Zone->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
		SetRootComponent(Zone);
		Leaf = CreateDefaultSubobject<UBoxComponent>(TEXT("Leaf"));
		Leaf->InitBoxExtent(FVector(10, 100, 100));
		Leaf->SetCollisionProfileName(TEXT("BlockAll"));
		Leaf->SetupAttachment(Zone);
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Zone;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Leaf;
	UPROPERTY(EditAnywhere) TObjectPtr<UCurveFloat> Opens;
	UPROPERTY() int32 Near = 0;
	UPROPERTY() float Time = 0;

	ON(Touched) void Come(const FTouched& By) { if (By.Other) Near++; }
	ON(Parted) void Leave(const FParted& By) { if (By.Other) Near--; }
	SIMULATE() void Move()
	{
		Time = FMath::Clamp(Time + (Near > 0 ? Match::DeltaTime() : -Match::DeltaTime()), 0.0f, 1.0f);
		Leaf->SetRelativeLocation(FVector(0, Opens ? Opens->GetFloatValue(Time) : 0.0f, 0));
	}
};

// Goes up with who is on it, waits, and comes down
UCLASS()
class ALift : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ALift()
	{
		Shape = CreateDefaultSubobject<UBoxComponent>(TEXT("Shape"));
		Shape->InitBoxExtent(FVector(150, 150, 10));
		Shape->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		SetRootComponent(Shape);
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
		Body->Type = EPurrBodyType::Kinematic;
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Shape;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() FVector From = FVector(0, 0, 0);
	UPROPERTY() float Way = 0;
	UPROPERTY() int32 Goes = 0;
	UPROPERTY() FTimerHandle Waits;

	ON(Spawned) void Begin()
	{
		From = GetActorLocation();
		GetWorldTimerManager().SetTimer(Waits, this, &ALift::Go, 0.3f, false);
	}
	void Go() { Goes = Way > 0 ? -1 : 1; }
	SIMULATE() void Move()
	{
		if (Goes == 0) return;
		Way = FMath::Clamp(Way + Goes * Match::DeltaTime(), 0.0f, 1.0f);
		SetActorLocation(FMath::Lerp(From, From + FVector(0, 0, 300), FMath::SmoothStep(0.0f, 1.0f, Way)));
		if (Way > 0 && Way < 1) return;
		Goes = 0;
		GetWorldTimerManager().SetTimer(Waits, this, &ALift::Go, 0.3f, false);
	}
};

UENUM()
enum class ECarries : uint8 { LetsGo, Throws, ThrowsSpeed, LetsGoLate, Swings };

// Holds a crate in front of it, and throws it
UCLASS()
class ACarrierBot : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ACarrierBot() { SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root"))); }
	UPROPERTY(EditAnywhere) TObjectPtr<ACrate> Has;
	UPROPERTY(EditAnywhere) ECarries Does = ECarries::LetsGo;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Go()
	{
		Ticks++;
		if (Ticks == 5)
		{
			Has->Body->SetSimulatePhysics(false);
			Has->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
		}
		if (Ticks < 40) SetActorLocationAndRotation(GetActorLocation() + FVector(200, 0, 0) * Match::DeltaTime(), GetActorRotation() + FRotator(0, Does == ECarries::Swings ? 120 : 0, 0) * Match::DeltaTime());
		if (Ticks == 40)
		{
			Has->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			Has->Body->SetSimulatePhysics(true);
			if (Does == ECarries::Throws || Does == ECarries::Swings) Has->Body->AddImpulse(FVector(3000, 0, 4000));
			if (Does == ECarries::ThrowsSpeed) Has->Body->SetPhysicsLinearVelocity(FVector(300, 0, 400));
		}
		if (Ticks == 42 && Does == ECarries::LetsGoLate) Has->Body->AddImpulse(FVector(3000, 0, 4000));
	}
};

// Blows up some ticks after it's told, and tells those near it
UCLASS()
class ABarrel : public ACrate
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) int32 Fuse = -1;
	SIMULATE() void Burn()
	{
		if (Fuse < 0 || --Fuse > 0) return;
		TArray<ABarrel*> Near;
		Match::SphereOverlapActors(Near, GetActorLocation(), 300, this);
		for (ABarrel* One : Near)
		{
			if (One->Fuse < 0) One->Fuse = 6;
			One->Body->AddRadialImpulse(GetActorLocation(), 400, 5000, RIF_Linear);
		}
		Destroy();
	}
};

// A belt: what lies on it goes along
UCLASS()
class ABelt : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ABelt()
	{
		Zone = CreateDefaultSubobject<UBoxComponent>(TEXT("Zone"));
		Zone->InitBoxExtent(FVector(400, 100, 30));
		Zone->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
		SetRootComponent(Zone);
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Zone;
	UPROPERTY() TArray<TObjectPtr<ACrate>> On;
	ON(Touched) void Come(const FTouched& By) { if (ACrate* Is = Cast<ACrate>(By.Other)) On.AddUnique(Is); }
	ON(Parted) void Leave(const FParted& By) { if (ACrate* Is = Cast<ACrate>(By.Other)) On.Remove(Is); }
	SIMULATE() void Drive()
	{
		for (ACrate* One : On)
		{
			const FVector Now = One->Body->GetPhysicsLinearVelocity();
			One->Body->SetPhysicsLinearVelocity(FVector(200, Now.Y, Now.Z));
		}
	}
};

// Takes a wall down that others hang on
UCLASS()
class AWrecker : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<AActor> Takes;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Go()
	{
		Ticks++;
		if (Ticks == 30 && Takes) Takes->Destroy();
	}
};

// Looks after another as a camera on a spring does
UCLASS()
class AFollower : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AFollower() { SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root"))); }
	UPROPERTY(EditAnywhere) TObjectPtr<AActor> After;
	UPROPERTY(EditAnywhere) FVector Behind = FVector(-300, 0, 150);
	SIMULATE() void Follow()
	{
		if (!After) return;
		const FVector To = After->GetActorTransform().TransformPosition(Behind);
		SetActorLocation(FMath::VInterpTo(GetActorLocation(), To, Match::DeltaTime(), 4));
		SetActorRotation(FQuat::Slerp(GetActorQuat(), (After->GetActorLocation() - GetActorLocation()).ToOrientationQuat(), 0.2f));
	}
};
