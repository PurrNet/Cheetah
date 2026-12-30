#pragma once

#include "CoreMinimal.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Shapes.h"
#include "Held.generated.h"

UENUM()
enum class EWork : uint8 { None, Slides, SlidesFast, TurnsSwing, TurnsTwist, Looks, Unlock, Break, Weaken, Target, NewLimit, Off };

// A body held by a constraint of its own to the world, or to another. The scene says how: what is free and what isn't
UCLASS()
class AHeld : public ACrate
{
	GENERATED_BODY()
public:
	AHeld()
	{
		Joint = CreateDefaultSubobject<UPhysicsConstraintComponent>(TEXT("Joint"));
		Joint->SetupAttachment(Shape);
		Joint->SetConstrainedComponents(Shape, NAME_None, nullptr, NAME_None);
		Joint->SetDisableCollision(true);
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPhysicsConstraintComponent> Joint;
	UPROPERTY(EditAnywhere) FVector Speed = FVector(0, 0, 0);
	UPROPERTY(EditAnywhere) FVector Spin = FVector(0, 0, 0);
	UPROPERTY(EditAnywhere) EWork Work = EWork::None;
	UPROPERTY(EditAnywhere) int32 WorkAt = 10;
	UPROPERTY(EditAnywhere) bool bWakes = true; // A constraint's new target wakes no body in Unreal
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Breaks = 0;
	UPROPERTY() bool bBroken = false;
	UPROPERTY() float Swing = 0;
	UPROPERTY() float Swing2 = 0;
	UPROPERTY() float Twist = 0;

	ON(Spawned) void Throw()
	{
		Body->SetPhysicsLinearVelocity(Speed);
		Body->SetPhysicsAngularVelocityInDegrees(Spin);
	}
	SIMULATE() void Go()
	{
		Ticks++;
		Swing = Joint->GetCurrentSwing1();
		Swing2 = Joint->GetCurrentSwing2();
		Twist = Joint->GetCurrentTwist();
		bBroken = Joint->IsBroken();
		if (Ticks != WorkAt) return;
		if (bWakes) Body->WakeAllRigidBodies();
		if (Work == EWork::Break) Joint->BreakConstraint();
		if (Work == EWork::Weaken) Joint->SetLinearBreakable(true, 1);
		if (Work == EWork::Target) Joint->SetLinearPositionTarget(FVector(0, 0, -100));
		if (Work == EWork::NewLimit) Joint->SetAngularSwing1Limit(ACM_Limited, 20);
		if (Work == EWork::Off) Joint->SetLinearPositionDrive(false, false, false);
		if (Work == EWork::Unlock) Joint->SetLinearXLimit(LCM_Free, 0);
		if (Work == EWork::SlidesFast) Joint->SetLinearVelocityTarget(FVector(0, 0, 300));
		if (Work == EWork::Looks) Joint->SetAngularOrientationTarget(FRotator(0, 60, 0));
	}
	ON(ConstraintBroken) void Snapped() { Breaks++; }
};
