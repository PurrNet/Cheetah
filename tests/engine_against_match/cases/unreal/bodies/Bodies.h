#pragma once

#include "CoreMinimal.h"
#include "Shapes.h"
#include "Bodies.generated.h"

UENUM()
enum class EPush : uint8
{
	None, Force, Accelerate, Impulse, Kick, TorqueRadians, TorqueDegrees, SpinUp, AngularImpulseRadians, AngularImpulseDegrees, AngularKick, ForceAt, ImpulseAt,
	Speed, SpeedMore, Spin, SpinMore, SpinRadians, Teleport, Turn, TeleportTo, GravityOff, GravityBlink, Freeze, FreezeAndGo, Sleep, Heavier, Damp, SpeedThenForce, ForceThenSpeed, Center, Twice
};

// Starts at a speed and a turn, and something is done to it at the tenth tick, or in ten ticks from there where it's a force
UCLASS()
class APushed : public ACrate
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FVector Speed = FVector(0, 0, 0);
	UPROPERTY(EditAnywhere) FVector Spin = FVector(0, 0, 0);
	UPROPERTY(EditAnywhere) EPush Push = EPush::None;
	UPROPERTY() FVector Goes = FVector(0, 0, 0);
	UPROPERTY() FVector Turns = FVector(0, 0, 0);
	UPROPERTY() float Weighs = 0;
	UPROPERTY() bool bAwake = false;
	UPROPERTY() bool bSimulates = false;
	UPROPERTY() int32 Ticks = 0;

	ON(Spawned) void Throw()
	{
		Body->SetPhysicsLinearVelocity(Speed);
		Body->SetPhysicsAngularVelocityInDegrees(Spin);
	}
	SIMULATE() void Go()
	{
		Ticks++;
		const FVector Way = FVector(3000, 1000, 2000);
		const FVector Side = GetActorLocation() + FVector(50, 0, 30);
		if (Ticks >= 10 && Ticks < 20)
		{
			if (Push == EPush::Force) Body->AddForce(Way * 10);
			if (Push == EPush::Accelerate) Body->AddForce(Way, true);
			if (Push == EPush::TorqueRadians) Body->AddTorqueInRadians(FVector(100000, 50000, 200000));
			if (Push == EPush::TorqueDegrees) Body->AddTorqueInDegrees(FVector(1000000, 500000, 2000000));
			if (Push == EPush::SpinUp) Body->AddTorqueInDegrees(FVector(100, 0, 500), true);
			if (Push == EPush::ForceAt) Body->AddForceAtLocation(Way * 10, Side);
			if (Push == EPush::Twice) { Body->AddForce(Way * 10); Body->AddForce(FVector(0, 0, 9800)); }
		}
		if (Ticks == 10)
		{
			if (Push == EPush::Impulse) Body->AddImpulse(Way);
			if (Push == EPush::Kick) Body->AddImpulse(Way / 10, true);
			if (Push == EPush::AngularImpulseRadians) Body->AddAngularImpulseInRadians(FVector(20000, 0, 50000));
			if (Push == EPush::AngularImpulseDegrees) Body->AddAngularImpulseInDegrees(FVector(200000, 0, 500000));
			if (Push == EPush::AngularKick) Body->AddAngularImpulseInDegrees(FVector(90, 0, 180), true);
			if (Push == EPush::ImpulseAt) Body->AddImpulseAtLocation(Way, Side);
			if (Push == EPush::Speed) Body->SetPhysicsLinearVelocity(Way / 10);
			if (Push == EPush::SpeedMore) Body->SetPhysicsLinearVelocity(Way / 10, true);
			if (Push == EPush::Spin) Body->SetPhysicsAngularVelocityInDegrees(FVector(90, 0, 180));
			if (Push == EPush::SpinMore) Body->SetPhysicsAngularVelocityInDegrees(FVector(90, 0, 180), true);
			if (Push == EPush::SpinRadians) Body->SetPhysicsAngularVelocityInRadians(FVector(0, 1, 2));
			if (Push == EPush::Teleport) SetActorLocation(GetActorLocation() + FVector(0, 300, 100), false, nullptr, ETeleportType::TeleportPhysics);
			if (Push == EPush::Turn) SetActorRotation(FRotator(20, 40, 60), ETeleportType::TeleportPhysics);
			if (Push == EPush::TeleportTo) TeleportTo(GetActorLocation() + FVector(0, 300, 100), FRotator(0, 45, 0));
			if (Push == EPush::GravityOff || Push == EPush::GravityBlink) Body->SetEnableGravity(false);
			if (Push == EPush::Freeze || Push == EPush::FreezeAndGo) Body->SetSimulatePhysics(false);
			if (Push == EPush::Sleep) Body->PutAllRigidBodiesToSleep();
			if (Push == EPush::Heavier) Body->SetMassOverrideInKg(40);
			if (Push == EPush::Damp) { Body->SetLinearDamping(3); Body->SetAngularDamping(3); }
			if (Push == EPush::SpeedThenForce) { Body->SetPhysicsLinearVelocity(Way / 10); Body->AddForce(Way * 10); }
			if (Push == EPush::ForceThenSpeed) { Body->AddForce(Way * 10); Body->SetPhysicsLinearVelocity(Way / 10); }
			if (Push == EPush::Center) Body->SetCenterOfMass(FVector(30, 0, 0));
		}
		if (Ticks == 12 && (Push == EPush::Heavier || Push == EPush::Center)) Body->AddImpulse(Way);
		if (Ticks == 25)
		{
			if (Push == EPush::GravityBlink) Body->SetEnableGravity(true);
			if (Push == EPush::FreezeAndGo) Body->SetSimulatePhysics(true);
		}
		Goes = Body->GetPhysicsLinearVelocity();
		Turns = Body->GetPhysicsAngularVelocityInDegrees();
		Weighs = Body->GetMass();
		bAwake = Body->IsAnyRigidBodyAwake();
		bSimulates = Body->IsSimulatingPhysics();
	}
};

// A ball that starts at a speed and a turn
UCLASS()
class AThrownBall : public ABall
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FVector Speed = FVector(0, 0, 0);
	UPROPERTY(EditAnywhere) FVector Spin = FVector(0, 0, 0);
	UPROPERTY() FVector Turns = FVector(0, 0, 0);
	ON(Spawned) void Throw()
	{
		Body->SetPhysicsLinearVelocity(Speed);
		Body->SetPhysicsAngularVelocityInDegrees(Spin);
	}
	SIMULATE() void Look() { Turns = Body->GetPhysicsAngularVelocityInDegrees(); }
};

UENUM()
enum class ELopsided : uint8 { AsMade, ShapeOff, ShapeMoved, Larger };

// A body whose weight isn't about its middle, given a speed and a spin in its first tick. At tick 20 its shapes change, and at
// 40 they're as they were
UCLASS()
class ALopsided : public ACrate
{
	GENERATED_BODY()
public:
	ALopsided()
	{
		Part = CreateDefaultSubobject<UBoxComponent>(TEXT("Part"));
		Part->InitBoxExtent(FVector(50, 50, 50));
		Part->SetCollisionProfileName(TEXT("PhysicsActor"));
		Part->SetupAttachment(Shape);
		Part->SetRelativeLocation(FVector(200, 0, 0));
		Body->GravityScale = 0;
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Part;
	UPROPERTY(EditAnywhere) ELopsided How = ELopsided::AsMade;
	UPROPERTY() FVector Goes = FVector(0, 0, 0);
	UPROPERTY() FVector Turns = FVector(0, 0, 0);
	UPROPERTY() FVector Middle = FVector(0, 0, 0);
	UPROPERTY() int32 Ticks = 0;

	SIMULATE() void Go()
	{
		Ticks++;
		if (Ticks == 1)
		{
			Body->SetPhysicsLinearVelocity(FVector(100, 200, 0));
			Body->SetPhysicsAngularVelocityInDegrees(FVector(0, 0, 150));
		}
		if (Ticks == 20 || Ticks == 40)
		{
			const bool bBack = Ticks == 40;
			if (How == ELopsided::ShapeOff) Part->SetCollisionEnabled(bBack ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
			if (How == ELopsided::ShapeMoved) Part->SetRelativeLocation(bBack ? FVector(200, 0, 0) : FVector(-100, 0, 0));
			if (How == ELopsided::Larger) Shape->SetBoxExtent(bBack ? FVector(50, 50, 50) : FVector(150, 50, 50));
		}
		Goes = Body->GetPhysicsLinearVelocity();
		Turns = Body->GetPhysicsAngularVelocityInDegrees();
		Middle = GetActorRotation().UnrotateVector(Body->GetCenterOfMass() - GetActorLocation());
	}
};

// Pushes another
UCLASS()
class AShover : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<ACrate> On;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Go()
	{
		Ticks++;
		if (Ticks == 10) On->Body->AddImpulse(FVector(3000, 1000, 2000));
	}
};

// Pushes everything around it once, or for ten ticks
UCLASS()
class ABlast : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ABlast() { SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root"))); }
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<ACrate>> All;
	UPROPERTY(EditAnywhere) bool bForce = false;
	UPROPERTY(EditAnywhere) bool bLinear = false;
	UPROPERTY(EditAnywhere) bool bChange = false;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Go()
	{
		Ticks++;
		for (ACrate* One : All)
		{
			if (Ticks == 5 && !bForce && !bLinear) One->Body->AddRadialImpulse(GetActorLocation(), 500, bChange ? 400 : 4000, RIF_Constant, bChange);
			if (Ticks == 5 && !bForce && bLinear) One->Body->AddRadialImpulse(GetActorLocation(), 500, bChange ? 400 : 4000, RIF_Linear, bChange);
			if (Ticks >= 5 && Ticks < 15 && bForce && !bLinear) One->Body->AddRadialForce(GetActorLocation(), 500, bChange ? 3000 : 30000, RIF_Constant, bChange);
			if (Ticks >= 5 && Ticks < 15 && bForce && bLinear) One->Body->AddRadialForce(GetActorLocation(), 500, bChange ? 3000 : 30000, RIF_Linear, bChange);
		}
	}
};

UENUM()
enum class EGo : uint8 { SetLocation, Offset, Local, Turn, SetBoth, Teleport };

// A body that code moves: what's in its way or on it is pushed or carried
UCLASS()
class ASlab : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ASlab()
	{
		Shape = CreateDefaultSubobject<UBoxComponent>(TEXT("Shape"));
		Shape->InitBoxExtent(FVector(150, 150, 20));
		Shape->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		SetRootComponent(Shape);
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
		Body->Type = EPurrBodyType::Kinematic;
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Shape;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) EGo By = EGo::SetLocation;
	UPROPERTY(EditAnywhere) FVector Speed = FVector(0, 0, 0);
	UPROPERTY(EditAnywhere) FRotator Spin = FRotator(0, 0, 0);
	UPROPERTY(EditAnywhere) bool bBack = false; // After a second
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Go()
	{
		Ticks++;
		const float Seconds = Match::DeltaTime();
		const FVector Step = Speed * (bBack && Ticks > 60 ? -Seconds : Seconds);
		if (By == EGo::SetLocation) SetActorLocation(GetActorLocation() + Step);
		if (By == EGo::Offset) AddActorWorldOffset(Step);
		if (By == EGo::Local) AddActorLocalOffset(Step);
		if (By == EGo::Turn) AddActorWorldRotation(Spin * Seconds);
		if (By == EGo::SetBoth) SetActorLocationAndRotation(GetActorLocation() + Step, GetActorRotation() + Spin * Seconds);
		if (By == EGo::Teleport) SetActorLocation(GetActorLocation() + Step, false, nullptr, ETeleportType::TeleportPhysics);
	}
};
