#include "Puck.h"

APuck::APuck()
{
	RootComponent = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

// What the code that spawned it left there
void APuck::Begin()
{
	const FVector At = GetActorLocation();
	const FVector Goes = Body->GetPhysicsLinearVelocity();
	UE_LOG(LogTemp, Log, TEXT("%d begins at %.0f %.0f %.0f, going %.0f %.0f %.0f, hit %d times"), Number, At.X, At.Y, At.Z, Goes.X, Goes.Y, Goes.Z, Hits);
}

void APuck::Step()
{
	if (++Age != 20) return;
	const FVector At = GetActorLocation();
	UE_LOG(LogTemp, Log, TEXT("%d is at %.0f %.0f %.0f"), Number, At.X, At.Y, At.Z);
}

void APuck::Gone()
{
	UE_LOG(LogTemp, Log, TEXT("%d goes at %d"), Number, Age);
}

void APuck::Hit(int32 By)
{
	Hits += By;
}

int32 APuck::Struck(int32 By)
{
	Hit(By);
	return Hits;
}

void APuck::Launch(const FVector& By)
{
	Body->SetPhysicsLinearVelocity(Body->GetPhysicsLinearVelocity() + By);
	SetActorLocation(GetActorLocation() + FVector(0, 0, 10));
}

void APuck::Rings()
{
	UE_LOG(LogTemp, Log, TEXT("%d rings at %d"), Number, Age);
}

APost::APost()
{
	RootComponent = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

void APost::Step()
{
	if (++Age == 60) UE_LOG(LogTemp, Log, TEXT("%s is %s"), *Named, GetActorLocation().Z > 40 ? TEXT("on the floor") : TEXT("under it"));
}

void AFlag::Step()
{
	if (++Age != 20) return;
	const FVector At = GetActorLocation();
	UE_LOG(LogTemp, Log, TEXT("The flag is at %.0f %.0f %.0f"), At.X, At.Y, At.Z);
}

AWagon::AWagon()
{
	Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Front = CreateDefaultSubobject<UPurrWheelComponent>(TEXT("Front"));
	Front->SetupAttachment(Box);
	Side = CreateDefaultSubobject<UBoxComponent>(TEXT("Side"));
	Side->SetupAttachment(Box);
	Side->SetRelativeLocation(FVector(0, 200, 0));
	Hitch = CreateDefaultSubobject<UPhysicsConstraintComponent>(TEXT("Hitch"));
	Hitch->SetupAttachment(Box);
}

void AWagon::Step()
{
	if (++Age != 20) return;
	const FVector At = GetActorLocation();
	FHitResult Hit;
	const bool bSide = Match::LineTrace(Hit, At + FVector(0, 200, 90), At + FVector(0, 200, -90));
	UE_LOG(LogTemp, Log, TEXT("%s wagon is at %.0f %.0f %.0f, its wheel driven by %.0f, its side there %d"), *Named, At.X, At.Y, At.Z, Front->GetDriveTorque(), bSide);
}

// By the world, where it is
void AWagon::Hold()
{
	Hitch->SetConstrainedComponents(Box, NAME_None, nullptr, NAME_None);
}

APuck* AThrower::Make(int32 Number, const FVector& At)
{
	APuck* Made = Match::Spawn<APuck>(Kind, At);
	Made->Number = Number;
	return Made;
}

void AThrower::Push(APuck* Puck, const FVector& By) const
{
	Puck->Body->AddImpulse(By, true);
}

void AThrower::Throw()
{
	Ticks++;
	if (Ticks == 1)
	{
		// Kept, then thrown by its body
		APuck* Made = Match::Spawn<APuck>(Kind, FVector(0, 0, 0));
		Kept = Made;
		UPurrBodyComponent* Its = Made->FindComponentByClass<UPurrBodyComponent>();
		if (Its) Its->SetPhysicsLinearVelocity(FVector(120, 0, 0));
		Made->Number = 1;
		Made->Hits += 2;
		UE_LOG(LogTemp, Log, TEXT("%d is there, %d hits, at %.0f a second"), Kept->Number, Kept->Hits, Kept->Body->GetPhysicsLinearVelocity().X);

		// Put elsewhere on a later line, and pushed by a method
		APuck* Second = Match::Spawn<APuck>(Kind, FVector(0, 1000, 0));
		Second->Number = 2;
		Ticks += 0;
		Second->SetActorLocation(FVector(0, 1000, 50));
		Push(Second, FVector(60, 0, 0));
		Push(Second, FVector(0, 60, 0));

		// One that stands still, as code says, though it was pushed before
		APuck* Third = Match::Spawn<APuck>(Kind, FVector(0, 2000, 0));
		Third->Number = 3;
		Push(Third, FVector(500, 0, 0));
		Third->Body->SetPhysicsLinearVelocity(FVector::ZeroVector);

		// By its own methods, by any name it has and by an interface
		APuck* Fourth = Make(8, FVector(0, 7000, 0));
		Fourth->Hit(1);
		Fourth->Launch(FVector(60, 0, 0));
		APuck* Same = Cast<APuck>(Fourth);
		Same->Launch(FVector(0, 0, 60));
		IStrikeable* Its8 = Cast<IStrikeable>(Fourth);
		const int32 Struck = Its8 ? Its8->Struck(2) : 0;
		Fourth->Rings();
		UE_LOG(LogTemp, Log, TEXT("%d was struck %d times, going %.0f"), Fourth->Number, Struck, Fourth->Speed());

		// Several, kept in a list
		for (int32 I = 0; I < 2; I++)
		{
			APuck* Each = Match::Spawn<APuck>(Kind, FVector(0, 3000 + 1000 * I, 0));
			All.Add(Each);
			Each->Number = 4 + I;
			All.Last()->Body->SetPhysicsLinearVelocity(FVector(0, 0, 60 * (I + 1)));
		}
	}
	if (Ticks == 1)
	{
		Plant();
		Roll();
	}
	if (Ticks == 2)
	{
		UE_LOG(LogTemp, Log, TEXT("%d and %d are kept"), Kept->Number, All[1]->Number);
		Kept->Hit(1);
		Later();
	}
}

void AThrower::Plant()
{
	APost* Stands = Match::Spawn<APost>(PostKind, FVector(-3000, 0, 60));
	Stands->Named = TEXT("The first post");

	// Every shape it comes with goes through the floor, or is of the kind the floor lets through
	APost* Falls = Match::Spawn<APost>(PostKind, FVector(-3500, 0, 60));
	Falls->Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Ignore);
	Falls->Named = TEXT("The second post");
	APost* Sinks = Match::Spawn<APost>(PostKind, FVector(-4000, 0, 60));
	Sinks->Body->SetCollisionObjectType(ECC_Pawn);
	Sinks->Named = TEXT("The third post");

	// Attached to one as new as it is, by its place on it
	APuck* Bearer = Make(7, FVector(0, 6000, 0));
	Bearer->Body->SetMassOverrideInKg(20);
	Bearer->Body->AddImpulse(FVector(Bearer->Body->GetMass() * 60, 0, 0));
	AFlag* Flag = Match::Spawn<AFlag>(FVector(0, 6000, 100));
	Flag->AttachToActor(Bearer, FAttachmentTransformRules::KeepWorldTransform);
	UE_LOG(LogTemp, Log, TEXT("%.0f kg, with a flag at %.0f"), Bearer->Body->GetMass(), Flag->GetActorLocation().Y);
}

// By what stands under it: a wheel, a box and a constraint, each by its name or looked for
void AThrower::Roll()
{
	AWagon* Free = Match::Spawn<AWagon>(WagonKind, FVector(0, 9000, 0));
	Free->Named = TEXT("The first");
	Free->Front->SetDriveTorque(5);
	Free->FindComponentByClass<UPurrWheelComponent>()->SetDriveTorque(Free->Front->GetDriveTorque() + 2);
	Free->Body->SetPhysicsLinearVelocity(FVector(60, 0, 0));
	TArray<UPurrWheelComponent*> Wheels;
	Free->GetComponents(Wheels);
	UE_LOG(LogTemp, Log, TEXT("%d wheel at %.0f, driven by %.0f"), Wheels.Num(), Wheels[0]->GetComponentLocation().Y, Wheels[0]->GetDriveTorque());

	AWagon* Held = Match::Spawn<AWagon>(WagonKind, FVector(0, 10000, 0));
	Held->Named = TEXT("The second");
	Held->Side->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Held->SetActorLocation(FVector(0, 11000, 0));
	Held->Hold();
	Held->Body->SetPhysicsLinearVelocity(FVector(60, 0, 0));
}

// Its own methods too, once it has begun
FMatchTask AThrower::Later()
{
	APuck* Made = Match::Spawn<APuck>(Kind, FVector(0, 5000, 0));
	Made->Number = 6;
	Made->Tags.Add(TEXT("Late"));
	Made->SetLifeSpan(0.5f);
	UE_LOG(LogTemp, Log, TEXT("%d has a tag: %d, and %.2f s left"), Made->Number, Made->ActorHasTag(TEXT("Late")) ? 1 : 0, Made->GetLifeSpan());
	co_await Match::NextTick();
	Made->Hit(3);
	Made->Body->SetPhysicsLinearVelocity(FVector(60, 0, 0));
	UE_LOG(LogTemp, Log, TEXT("%d was hit %d times, and still has it: %d"), Made->Number, Made->Hits, Made->ActorHasTag(TEXT("Late")) ? 1 : 0);
}
