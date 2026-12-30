#include "Hinged.h"

ACargo::ACargo()
{
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(50));
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Mass = 1000;
	Body->LinearDamping = Body->AngularDamping = 0;
}

// A constraint of an Actor's own, by which the world holds it
static UPhysicsConstraintComponent* Fixes(ACargo* What, UPhysicsConstraintComponent* By)
{
	By->SetupAttachment(What->Box);
	By->SetConstrainedComponents(What->Box, NAME_None, nullptr, NAME_None);
	By->SetDisableCollision(true);
	By->SetLinearDriveAccelerationMode(false);
	By->SetAngularDriveAccelerationMode(false);
	return By;
}

AHatch::AHatch()
{
	Box->SetBoxExtent(FVector(50, 5, 100));
	Body->Mass = 200;
	Hinge = Fixes(this, CreateDefaultSubobject<UPhysicsConstraintComponent>(TEXT("Hinge")));
	Hinge->SetRelativeLocation(FVector(-50, 0, 0));
	Hinge->SetAngularTwistLimit(ACM_Locked, 0);
	Hinge->SetAngularSwing2Limit(ACM_Locked, 0);
}

AWinch::AWinch()
{
	Hook = CreateDefaultSubobject<UBoxComponent>(TEXT("Hook"));
	Hook->SetBoxExtent(FVector(25));
	Hook->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Hook;
	Holds.Add(CreateDefaultSubobject<UPhysicsConstraintComponent>(TEXT("Hold1")));
	Holds.Add(CreateDefaultSubobject<UPhysicsConstraintComponent>(TEXT("Hold2")));
	for (UPhysicsConstraintComponent* One : Holds) One->SetupAttachment(Hook);
	Holds[0]->SetRelativeLocation(FVector(0, 0, -25));
}

AElevator::AElevator()
{
	Box->SetBoxExtent(FVector(50, 50, 10));
	Body->Mass = 200;
	Rail = Fixes(this, CreateDefaultSubobject<UPhysicsConstraintComponent>(TEXT("Rail")));
	Rail->SetAngularTwistLimit(ACM_Locked, 0);
	Rail->SetAngularSwing1Limit(ACM_Locked, 0);
	Rail->SetAngularSwing2Limit(ACM_Locked, 0);
}

AGazer::AGazer()
{
	Box->SetBoxExtent(FVector(15));
	Body->Mass = 27;
	Neck = Fixes(this, CreateDefaultSubobject<UPhysicsConstraintComponent>(TEXT("Neck")));
}

ASash::ASash()
{
	Body->Mass = 10;
	Body->GravityScale = 0;
	Rail = CreateDefaultSubobject<UPhysicsConstraintComponent>(TEXT("Rail"));
	Rail->SetupAttachment(Box);
	Rail->SetAngularTwistLimit(ACM_Locked, 0);
	Rail->SetAngularSwing1Limit(ACM_Locked, 0);
	Rail->SetAngularSwing2Limit(ACM_Locked, 0);
}

ARope::ARope()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Hold = CreateDefaultSubobject<UPhysicsConstraintComponent>(TEXT("Hold"));
	Hold->SetupAttachment(RootComponent);
}

static FString Near(const FVector& At)
{
	return FString::Printf(TEXT("%d %d %d"), FMath::RoundToInt32(At.X), FMath::RoundToInt32(At.Y), FMath::RoundToInt32(At.Z));
}

void AHatch::Swing()
{
	Ticks++;
	Angle = Hinge->GetCurrentSwing1();
	if (Ticks == 1)
	{
		Hinge->SetAngularSwing1Limit(ACM_Limited, 90);
		Hinge->SetAngularDriveMode(EAngularDriveMode::TwistAndSwing); // It's SLERP until it's set, which turns no hinge
		Hinge->SetAngularVelocityDriveTwistAndSwing(false, true);
		Hinge->SetAngularDriveParams(0, 1e7f, 0);
		Hinge->SetAngularVelocityTarget(FVector(0, 0, 0.125f)); // Turns a second
	}
	if (Ticks == 61) UE_LOG(LogTemp, Display, TEXT("door: after a second the door is at %.0f, twisted %.0f and bent %.0f, its edge at %s"), Hinge->GetCurrentSwing1(), Hinge->GetCurrentTwist(), Hinge->GetCurrentSwing2(),
		*Near(GetActorTransform().TransformPosition(FVector(50, 0, 0))));
	if (Ticks == 179) Hinge->GetConstraintForce(Pull, Bend);
	if (Ticks == 180) UE_LOG(LogTemp, Display, TEXT("door: it hangs by %s, and turns by %s"), *Near(Pull), *Near(Bend / 100));
	if (Ticks == 180) UE_LOG(LogTemp, Display, TEXT("door: and at %.0f at its limit, which is %s"), Hinge->GetCurrentSwing1(), Hinge->IsBroken() ? TEXT("broken") : TEXT("whole"));
	if (Ticks == 181)
	{
		Hinge->SetAngularVelocityDriveTwistAndSwing(false, false);
		Hinge->SetOrientationDriveTwistAndSwing(false, true);
		Hinge->SetAngularOrientationTarget(FRotator(0, 30, 0));
		Hinge->SetAngularDriveParams(2e8f, 1e8f, 0);
	}
	if (Ticks == 360) UE_LOG(LogTemp, Display, TEXT("door: a spring has it at %.0f"), Hinge->GetCurrentSwing1());
	if (Ticks == 361) Hinge->SetAngularSwing1Limit(ACM_Limited, 10);
	if (Ticks == 420) UE_LOG(LogTemp, Display, TEXT("door: a new limit at %.0f"), Hinge->GetCurrentSwing1());
	if (Ticks == 421)
	{
		Hinge->BreakConstraint();
		UE_LOG(LogTemp, Display, TEXT("door: taken off its hinge %d, at %.0f"), Hinge->IsBroken(), Hinge->GetCurrentSwing1());
	}
}

void AWinch::Grip(UPhysicsConstraintComponent* By, ACargo* What)
{
	By->SetWorldLocation((GetActorLocation() + What->GetActorLocation()) / 2);
	By->SetConstrainedComponents(What->Box, NAME_None, Hook, NAME_None);
}

void AWinch::Work()
{
	Ticks++;
	Highest = FMath::Max(Highest, Crate->GetActorLocation().Z);
	UPhysicsConstraintComponent* const First = Holds[0];
	if (Ticks == 1) UE_LOG(LogTemp, Display, TEXT("crane: a crane has %d constraints, and its first holds nothing: at %s, broken %d, by %s"), Holds.Num(), *Near(First->GetComponentLocation()), First->IsBroken(),
		First->GetOwner() == this ? TEXT("itself") : TEXT("another"));
	if (Ticks == 60) Grip(First, Crate);
	if (Ticks == 61) UE_LOG(LogTemp, Display, TEXT("crane: held from %s, %d"), *Near(First->GetComponentLocation()), IsHeld());
	if (Ticks > 60 && Ticks <= 120) AddActorWorldOffset(FVector(0, 0, 5));
	if (Ticks == 180)
	{
		FVector Force, Torque;
		First->GetConstraintForce(Force, Torque);
		Pull = Force;
		UE_LOG(LogTemp, Display, TEXT("crane: 300 cm up at %s, by %.0f in a tick, %.0f across"), *Near(Crate->GetActorLocation()), Force.Z, Force.Size2D());
		First->SetLinearBreakable(true, 1000); // Of what lies at rest, as it next moves
	}
	if (Ticks == 200) AddActorWorldOffset(FVector(0, 0, 1));
	if (Ticks == 299) UE_LOG(LogTemp, Display, TEXT("crane: let go of %d, and it lies at %s"), !IsHeld(), *Near(Crate->GetActorLocation()));
	if (Ticks == 300)
	{
		First->SetLinearBreakable(false, 0);
		SetActorLocation(Crate->GetActorLocation() + FVector(0, 0, 150), false, nullptr, ETeleportType::TeleportPhysics);
		Grip(First, Crate); // Where this has just moved to, in the same tick
	}
	if (Ticks == 301) UE_LOG(LogTemp, Display, TEXT("crane: held again %d, from %s"), IsHeld(), *Near(First->GetComponentLocation()));
	if (Ticks > 301 && Ticks <= 321) AddActorWorldOffset(FVector(0, 0, 5));
	if (Ticks == 380)
	{
		UE_LOG(LogTemp, Display, TEXT("crane: and up at %s"), *Near(Crate->GetActorLocation()));
		First->BreakConstraint();
		for (UPhysicsConstraintComponent* One : Holds) UE_LOG(LogTemp, Display, TEXT("crane: broken %d"), One->IsBroken());
	}
	if (Ticks == 390) First->SetConstrainedComponents(Hook, NAME_None, Hook, NAME_None); // Which holds nothing, and is said
	if (Ticks == 400) Grip(First, Crate);
	if (Ticks == 410) First->SetAngularSwing1Limit(ACM_Limited, 30);
	if (Ticks == 420) First->SetLinearXLimit(LCM_Free, 0);
	if (Ticks == 430) UE_LOG(LogTemp, Display, TEXT("crane: its settings hold nothing, and break nothing %d"), !First->IsBroken());
	TArray<UPhysicsConstraintComponent*> Found;
	GetComponents(Found);
	if (Ticks == 381) UE_LOG(LogTemp, Display, TEXT("crane: it has %d, the first %d, and a crate's is none %d"), Found.Num(), FindComponentByClass<UPhysicsConstraintComponent>() == First, Crate->FindComponentByClass<UPhysicsConstraintComponent>() == nullptr);
}

void AElevator::Ride()
{
	Ticks++;
	if (Ticks == 1)
	{
		Rail->SetLinearZLimit(LCM_Limited, 200);
		Rail->SetLinearPositionDrive(false, false, true);
		Rail->SetLinearVelocityDrive(false, false, true);
		Rail->SetLinearDriveParams(4e5f, 1e5f, 0);
		Rail->SetLinearPositionTarget(FVector(0, 0, 150));
	}
	if (Ticks == 180) UE_LOG(LogTemp, Display, TEXT("lift: the lift is at %s"), *Near(GetActorLocation()));
	if (Ticks == 181) Rail->SetLinearPositionTarget(FVector(0, 0, -230));
	if (Ticks == 400) UE_LOG(LogTemp, Display, TEXT("lift: and at the end of its rail at %s"), *Near(GetActorLocation()));
	if (Ticks == 401) Rail->SetLinearZLimit(LCM_Locked, 0);
	if (Ticks == 460) UE_LOG(LogTemp, Display, TEXT("lift: and locked where it was made at %s"), *Near(GetActorLocation()));
}

void AGazer::Look()
{
	Ticks++;
	if (Ticks == 1)
	{
		Neck->SetAngularSwing1Limit(ACM_Free, 0);
		Neck->SetAngularSwing2Limit(ACM_Free, 0);
		Neck->SetAngularTwistLimit(ACM_Free, 0);
		Neck->SetAngularDriveMode(EAngularDriveMode::SLERP);
		Neck->SetOrientationDriveSLERP(true);
		Neck->SetAngularVelocityDriveSLERP(true);
		Neck->SetAngularDriveAccelerationMode(true);
		Neck->SetAngularDriveParams(100, 20, 0);
	}
	if (Ticks == 1 || Ticks == 200) Neck->SetAngularOrientationTarget(Ticks == 1 ? FRotator(20, 40, 0) : FRotator(0, -60, 10));
	if (Ticks == 199 || Ticks == 400)
	{
		const FRotator Is = GetActorRotation();
		UE_LOG(LogTemp, Display, TEXT("head: the head looks %.0f up, %.0f round and %.0f over"), Is.Pitch, Is.Yaw, Is.Roll);
	}
	// Motors that turn nothing, as in Unreal, which the match says
	if (Ticks == 410) Neck->SetAngularTwistLimit(ACM_Locked, 0);
	if (Ticks == 420) Neck->SetAngularDriveMode(EAngularDriveMode::TwistAndSwing);
	if (Ticks == 430) Neck->SetAngularVelocityDriveTwistAndSwing(true, false);
	if (Ticks == 440)
	{
		Neck->SetAngularDriveMode(EAngularDriveMode::SLERP);
		Neck->SetOrientationDriveSLERP(false);
		Neck->SetAngularVelocityDriveSLERP(false);
	}
}

void ASash::Slide()
{
	const int32 Opened = bOpens ? 30 : 0;
	Ticks++;
	if (Ticks == 1)
	{
		From = GetActorLocation().Y;
		if (bOpens) Body->SetSimulatePhysics(false);
		if (bOpens) Rail->SetConstrainedComponents(Frame->Box, NAME_None, Box, NAME_None);
		else Rail->SetConstrainedComponents(Box, NAME_None, Frame->Box, NAME_None);
		Rail->SetLinearYLimit(LCM_Limited, 200);
		Rail->SetLinearPositionDrive(false, true, false);
		Rail->SetLinearVelocityDrive(false, true, false);
		Rail->SetLinearDriveParams(400, 40, 0);
		Rail->SetLinearPositionTarget(FVector(0, bOpens ? -100 : 100, 0));
	}
	if (Ticks == Opened) Body->SetSimulatePhysics(true);
	const float Is = GetActorLocation().Y - From;
	Farthest = FMath::Max(Farthest, Is);
	const TCHAR* const Says = bOpens ? TEXT("door held still") : TEXT("sash");
	if (Ticks == Opened + 16) UE_LOG(LogTemp, Display, TEXT("%s: a quarter second on it's at %.0f"), Says, Is);
	if (Ticks == Opened + 90) UE_LOG(LogTemp, Display, TEXT("%s: it stands at %.0f, and was no farther than %.0f"), Says, Is, Farthest);
}

void ARope::Hang()
{
	Ticks++;
	if (Ticks == 1 || (Ticks == 60 && bAgain)) Tie();
	if (Ticks == 60) Destroy();
}

void ALantern::Hangs()
{
	Ticks++;
	if (Ticks == 60 || Ticks == 90) UE_LOG(LogTemp, Display, TEXT("rope: its crate is at %.0f"), GetActorLocation().Z);
}
