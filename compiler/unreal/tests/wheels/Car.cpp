#include "Car.h"
#include "Components/BoxComponent.h"

// It stands on what the level is made of, and not on a Pawn
static void StandOnLevel(UPurrWheelComponent* Wheel)
{
	Wheel->WheelTraceCollisionResponses.SetAllChannels(ECR_Ignore);
	Wheel->WheelTraceCollisionResponses.SetResponse(ECC_WorldStatic, ECR_Block);
	Wheel->WheelTraceCollisionResponses.SetResponse(ECC_WorldDynamic, ECR_Block);
}

UFrontWheel::UFrontWheel()
{
	WheelRadius = 35;
	SuspensionMaxDrop = 10;
	StandOnLevel(this);
}

ACar::ACar()
{
	PrimaryActorTick.bCanEverTick = true;
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(200, 90, 10));
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	FrontLeft = CreateDefaultSubobject<UFrontWheel>(TEXT("FrontLeft"));
	FrontRight = CreateDefaultSubobject<UFrontWheel>(TEXT("FrontRight"));
	Rear.Add(CreateDefaultSubobject<UPurrWheelComponent>(TEXT("RearLeft")));
	Rear.Add(CreateDefaultSubobject<UPurrWheelComponent>(TEXT("RearRight")));
	const TArray<UPurrWheelComponent*> All = { FrontLeft, FrontRight, Rear[0], Rear[1] };
	for (int32 i = 0; i < All.Num(); i++)
	{
		All[i]->SetupAttachment(RootComponent);
		All[i]->SetRelativeLocation(FVector(i < 2 ? 130 : -130, i % 2 ? 80 : -80, -30));
	}
	for (UPurrWheelComponent* Wheel : Rear)
	{
		Wheel->WheelRadius = 35;
		StandOnLevel(Wheel);
	}
}

void ACar::Tune()
{
	FrontLeft->SetSuspensionDamping(4000);
	FrontRight->SetSuspensionDamping(FrontLeft->GetSuspensionDamping());
	FrontLeft->SetSuspensionForceHeight(10);
	for (UPurrWheelComponent* Wheel : Rear) Worn.Add(Wheel, 0);
}

void ACar::Drive()
{
	Ticks++;
	if (Ticks == 40) Gear = EGear::Drive;
	if (Ticks == 90) Gear = EGear::Turn;
	if (Ticks == 110) Gear = EGear::Stop;
	const float Steer = Gear == EGear::Turn ? 10 : 0;
	FrontLeft->SetSteerAngle(Steer);
	FrontRight->SetSteerAngle(Steer);
	for (UPurrWheelComponent* Wheel : Rear)
	{
		Push(Wheel, Gear == EGear::Drive ? 400 : 0);
		Wheel->SetBrakeTorque(Gear == EGear::Stop ? 2000 : 0);
	}
	if (Rear[0]->IsGrounded()) Slip = Rear[0]->GetSidewaysSlip();
	if (Ticks == 109) Skid(FrontLeft, FrontLeft->GetSidewaysSlip());
}

float ACar::Load() const
{
	return FrontLeft->GetGroundForce() + FrontRight->GetGroundForce() + Rear[0]->GetGroundForce() + Rear[1]->GetGroundForce();
}

void ACar::Wear()
{
	for (UPurrWheelComponent* Wheel : Rear) Worn[Wheel] += FMath::Abs(Wheel->GetForwardSlip());
	if (bQuiet) return;
	const FVector At = GetActorLocation();
	if (Ticks == 1) UE_LOG(LogTemp, Display, TEXT("in the air %d, %.0f N on the ground"), !FrontLeft->IsGrounded(), Load());
	if (Ticks == 39)
	{
		UE_LOG(LogTemp, Display, TEXT("at rest at %.0f, its weight on the ground %d, a wheel damped by %.0f"), At.Z, FMath::Abs(Load() / (Body->GetMass() * 9.8f) - 1) < 0.05f,
			FrontRight->GetSuspensionDamping());
		UE_LOG(LogTemp, Display, TEXT("the wheel at %.0f %.0f %.0f, off its rest by %.1f, holding a quarter %d"), FrontLeft->GetComponentLocation().X, FrontLeft->GetComponentLocation().Y,
			FrontLeft->GetComponentLocation().Z, FMath::Abs(FrontLeft->GetSuspensionOffset()), FMath::Abs(FrontLeft->GetSprungMass() * 4 / Body->GetMass() - 1) < 0.05f);
		UE_LOG(LogTemp, Display, TEXT("it stands at %.0f, up is %.0f, ahead %.0f, right %.0f"), FrontLeft->GetGroundPoint().Z, FrontLeft->GetGroundNormal().Z, FrontLeft->GetGroundForwardVector().X,
			FrontLeft->GetGroundRightVector().Y);
	}
	if (Ticks == 89)
	{
		UE_LOG(LogTemp, Display, TEXT("drove %.0f cm at %.0f cm/s, %.0f across"), At.X, Body->GetPhysicsLinearVelocity().X, At.Y);
		UE_LOG(LogTemp, Display, TEXT("its wheels roll as fast %d, %.0f rpm is %.0f degrees a second"), FMath::Abs(FrontLeft->GetWheelAngularVelocity() * FrontLeft->GetWheelRadius() - Body->GetPhysicsLinearVelocity().X) < 5,
			FrontLeft->GetRPM(), FMath::RadiansToDegrees(FrontLeft->GetWheelAngularVelocity()));
		UE_LOG(LogTemp, Display, TEXT("the driven slip ahead %d, the others hardly %d"), Rear[0]->GetForwardSlip() > 0.01f, FMath::Abs(FrontLeft->GetForwardSlip()) < 0.01f);
	}
	if (Ticks == 100)
	{
		UE_LOG(LogTemp, Display, TEXT("turned right %d, its wheel by %.0f more"), GetActorRotation().Yaw > 0.5f, FrontLeft->GetGroundForwardVector().Rotation().Yaw - GetActorRotation().Yaw);
		UE_LOG(LogTemp, Display, TEXT("and slides across %d"), Slip != 0);
	}
	if (Ticks == 125) UE_LOG(LogTemp, Display, TEXT("braked to %.0f cm/s, its rear tires worn by %.1f and %.1f"), Body->GetPhysicsLinearVelocity().Size(), Worn[Rear[0]], Worn[Rear[1]]);
}

void ACar::Skid(UPurrWheelComponent* Wheel, float How)
{
	Skids += How;
	Skidded = Wheel;
}

void ACar::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ShownRPM = FrontLeft->GetRPM();
	if (FrontLeft->IsGrounded()) FramesDown++;
}

void AMechanic::Settings(UPurrWheelComponent* Wheel)
{
	const FVector Rest = Wheel->GetRestLocation();
	Wheel->SetWheelRadius(Wheel->GetWheelRadius() + 5);
	Wheel->SetWheelMass(30);
	Wheel->SetWheelDampingRate(0.5f);
	Wheel->SetSuspensionMaxRaise(20);
	Wheel->SetSuspensionMaxDrop(Wheel->GetSuspensionMaxDrop() + 5);
	Wheel->SetSuspensionForceHeight(12);
	Wheel->SetSpringRate(40000);
	Wheel->SetSuspensionExpansionLimited(!Wheel->IsSuspensionExpansionLimited());
	FPurrWheelFriction Grip = Wheel->GetForwardFriction();
	Grip.Stiffness = 2;
	Wheel->SetForwardFriction(Grip);
	Wheel->SetSidewaysFriction(Wheel->GetForwardFriction());
	UE_LOG(LogTemp, Display, TEXT("set: radius %.0f, mass %.0f, damped %.2f, up %.0f, down %.0f, pushed at %.0f, spring %.0f, limited %d, grips %.0f %.1f"), Wheel->GetWheelRadius(),
		Wheel->GetWheelMass(), Wheel->GetWheelDampingRate(), Wheel->GetSuspensionMaxRaise(), Wheel->GetSuspensionMaxDrop(), Wheel->GetSuspensionForceHeight(), Wheel->GetSpringRate(),
		Wheel->IsSuspensionExpansionLimited(), Wheel->GetSidewaysFriction().Stiffness, Wheel->GetSidewaysFriction().ExtremumSlip);
	UE_LOG(LogTemp, Display, TEXT("it rests where it did %d"), FVector::Dist(Rest, Wheel->GetRestLocation()) < 0.01f);
	Wheel->SetRestLocation(Rest + FVector(0, 0, 5));
	UE_LOG(LogTemp, Display, TEXT("and then at %.0f %.0f %.0f"), Wheel->GetRestLocation().X, Wheel->GetRestLocation().Y, Wheel->GetRestLocation().Z);
}

void AMechanic::Look()
{
	Ticks++;
	if (Ticks == 3 && Drops) Match::Spawn(Drops, FVector(0, 4000, 100));
	if (Ticks == 1)
	{
		TArray<UPurrWheelComponent*> Wheels;
		Car->GetComponents(Wheels);
		int32 All = 0;
		for (UPurrWheelComponent* Wheel : Match::FindAll<UPurrWheelComponent>()) All += Wheel->GetOwner() == Car || Wheel->GetOwner<ACar>() == Big;
		UE_LOG(LogTemp, Display, TEXT("the car has %d wheels, its first is its first %d, the level has %d"), Wheels.Num(), Car->FindComponentByClass<UPurrWheelComponent>() == Car->FrontLeft, All);
		UE_LOG(LogTemp, Display, TEXT("a mechanic has none %d"), FindComponentByClass<UPurrWheelComponent>() == nullptr);
		UE_LOG(LogTemp, Display, TEXT("one twice the size: radius %.0f of its own, resting at %.0f %.0f %.0f, pushed at %.0f"), Big->FrontLeft->GetWheelRadius(), Big->FrontLeft->GetRestLocation().X,
			Big->FrontLeft->GetRestLocation().Y, Big->FrontLeft->GetRestLocation().Z, Big->FrontLeft->GetSuspensionForceHeight());
	}
	if (Ticks == 39)
	{
		// Its class's wheels were made for its own size, and the level's for theirs
		const UPurrWheelComponent* A = Made->FrontLeft;
		const UPurrWheelComponent* B = Big->FrontLeft;
		UE_LOG(LogTemp, Display, TEXT("one that code makes of the class at twice the size is as the level's %d %d %d"), FVector::Dist(A->GetRestLocation(), B->GetRestLocation()) < 0.01f,
			FMath::Abs(A->GetComponentLocation().Z - B->GetComponentLocation().Z) < 0.01f, A->GetWheelRadius() == B->GetWheelRadius() && A->GetSuspensionForceHeight() == B->GetSuspensionForceHeight());
		UE_LOG(LogTemp, Display, TEXT("the big one is at rest at %.0f, its wheel at %.0f %.0f %.0f"), Big->GetActorLocation().Z, Big->FrontLeft->GetComponentLocation().X, Big->FrontLeft->GetComponentLocation().Y,
			Big->FrontLeft->GetComponentLocation().Z);
		UE_LOG(LogTemp, Display, TEXT("on no Actor %d, it blocks %d %d"), Car->FrontLeft->GetGroundActor() == nullptr, Car->FrontLeft->BlocksChannel(ECC_WorldStatic), Car->FrontLeft->BlocksChannel(ECollisionChannel::ECC_Pawn));
		Settings(Big->Rear[1]);
	}
	if (Ticks == 40)
	{
		Car->FrontLeft->ConfigureVehicleSubsteps(500, 8, 2);
		Car->FrontLeft->SetSprungMass(500);
		UE_LOG(LogTemp, Display, TEXT("given %.0f kg"), Car->FrontLeft->GetSprungMass());
		Car->FrontLeft->ResetSprungMasses();
	}
	if (Ticks == 42) // Read of the same wheel its line sets, and of another's Actor's own field in the line that sets it
	{
		Car->FrontLeft->SetSpringRate(Car->FrontLeft->GetSpringRate() + 1000);
		Car->Slip = Car->Slip + 1;
		UE_LOG(LogTemp, Display, TEXT("its spring is %.0f"), Car->FrontLeft->GetSpringRate());
	}
	if (Ticks == 42) UE_LOG(LogTemp, Display, TEXT("and its own again %d"), Car->FrontLeft->GetSprungMass() < 400);
	if (Ticks == 60)
	{
		Big->FrontLeft->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Ignore);
		Big->FrontRight->SetWheelEnabled(false);
		Big->Rear[0]->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Ignore);
	}
	if (Ticks == 62) UE_LOG(LogTemp, Display, TEXT("the big one stands on %d %d %d %d"), Big->FrontLeft->IsGrounded(), Big->FrontRight->IsGrounded(), Big->Rear[0]->IsGrounded(), Big->Rear[1]->IsGrounded());
	if (Ticks == 64) UE_LOG(LogTemp, Display, TEXT("one is on %d, one off %d"), Big->Rear[1]->IsWheelEnabled(), !Big->FrontRight->IsWheelEnabled());
	if (Ticks == 63)
	{
		ACar* Next = Match::Spawn<ACar>(FVector(0, 3000, 200));
		Next->SetActorScale3D(FVector(2));
	}
	if (Ticks == 95)
	{
		const FRotator Turn = Car->FrontLeft->GetComponentRotation();
		UE_LOG(LogTemp, Display, TEXT("a wheel seen turned %d and rolled %d"), Turn.Yaw != 0, Turn.Pitch != 0);
	}
}
