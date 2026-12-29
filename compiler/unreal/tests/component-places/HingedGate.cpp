#include "HingedGate.h"

AHingedGate::AHingedGate()
{
	Hinge = CreateDefaultSubobject<USceneComponent>(TEXT("Hinge"));
	Hinge->SetupAttachment(RootComponent);
	Hinge->SetRelativeLocation(FVector(100, 0, 0));
	Panel = CreateDefaultSubobject<UBoxComponent>(TEXT("Panel"));
	Panel->SetBoxExtent(FVector(100, 10, 50));
	Panel->SetRelativeLocation(FVector(100, 0, 0));
	Panel->SetupAttachment(Hinge);
	Panel->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Bell = CreateDefaultSubobject<UArrowComponent>(TEXT("Bell"));
	Bell->SetRelativeLocation(FVector(100, 0, 50));
	Bell->SetupAttachment(Panel);
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Type = EPurrBodyType::Kinematic;
}

double AHingedGate::Top(double X, double Y) const
{
	FHitResult Hit;
	const FVector At = GetActorLocation() + FVector(X, Y, 0);
	return Match::LineTrace(Hit, At + FVector(0, 0, 900), At - FVector(0, 0, 900)) ? Hit.Location.Z - At.Z : -1000;
}

void AHingedGate::Say(const TCHAR* When)
{
	const FVector At = BellAt() - GetActorLocation();
	Rang = At;
	const FVector Mid = (Hinge->GetComponentLocation() + Bell->GetComponentLocation()) * 0.5 - GetActorLocation();
	OnPanel = Top(Mid.X, Mid.Y);
	Tops = FVector(Top(250, 0), Top(100, 150), Top(100, 380));
	UE_LOG(LogTemp, Display, TEXT("%s: %.0f at 250 0, %.0f at 100 150, %.0f at 100 380, bell %.0f %.0f %.0f faces %.0f"), When, Top(250, 0), Top(100, 150), Top(100, 380), At.X, At.Y, At.Z, Bell->GetComponentRotation().Yaw);
}

void AHingedGate::Step()
{
	Ticks++;
	if (Ticks == 2) Say(TEXT("shut"));
	if (Ticks >= 3 && Ticks <= 47) Hinge->AddLocalRotation(FRotator(0, 2, 0));
	if (Ticks == 49) Say(TEXT("open"));
	if (Ticks == 50) Hinge->SetRelativeScale3D(FVector(2, 1, 1));
	if (Ticks == 52) Say(TEXT("long"));
	if (Ticks == 53) SetActorScale3D(FVector(1, 1, 2));
	if (Ticks == 55) Say(TEXT("tall"));
	if (Ticks == 56) Hinge->SetRelativeTransform(FTransform(FRotator::ZeroRotator, FVector(100, 0, 100)));
	if (Ticks == 58) Say(TEXT("raised"));
}

APlacer::APlacer()
{
	Mount = CreateDefaultSubobject<USceneComponent>(TEXT("Mount"));
	Mount->SetupAttachment(RootComponent);
	Eye = CreateDefaultSubobject<UCameraComponent>(TEXT("Eye"));
	Eye->SetupAttachment(Mount);
	Muzzles.Add(CreateDefaultSubobject<USceneComponent>(TEXT("Left")));
	Muzzles.Add(CreateDefaultSubobject<USceneComponent>(TEXT("Right")));
	for (USceneComponent* One : Muzzles) One->SetupAttachment(RootComponent);
	Eye->SetRelativeLocation(FVector(50, 0, 0));
	Muzzles[0]->SetRelativeLocation(FVector(0, -20, 0));
	Muzzles[1]->SetRelativeLocation(FVector(0, 20, 0));
}

void APlacer::Told(USceneComponent* One, const TCHAR* What) const
{
	if (!One) return;
	const FVector At = One->GetComponentLocation(), To = One->GetForwardVector(), On = One->GetRelativeLocation();
	UE_LOG(LogTemp, Display, TEXT("%s is at %.0f %.0f %.0f, forward %.1f %.1f %.1f, on it at %.0f %.0f %.0f of %.1f"), What, At.X, At.Y, At.Z, To.X, To.Y, To.Z, On.X, On.Y, On.Z, One->GetComponentScale().X);
}

void APlacer::Step()
{
	Ticks++;
	Told(None, TEXT("none"));
	if (Ticks == 3 && Makes) Made = Match::Spawn<AHingedGate>(Makes, GetActorLocation() + FVector(0, 3000, 0));
	if (Ticks == 1)
	{
		Told(Eye, TEXT("the eye"));
		Mount->SetRelativeLocationAndRotation(FVector(0, 0, 100), FRotator(0, 90, 0));
		Told(Eye, TEXT("turned"));
		SetActorLocation(GetActorLocation() + FVector(1000, 0, 0)); // Seen by the lines after it
		Told(Eye, TEXT("walked"));
		Eye->SetWorldLocation(FVector(0, 0, 500));
		Eye->SetWorldRotation(FRotator::ZeroRotator);
		Told(Eye, TEXT("put"));
		Eye->AddWorldOffset(FVector(10, 0, 0));
		Eye->AddLocalOffset(FVector(10, 0, 0));
		Eye->AddRelativeLocation(FVector(10, 0, 0));
		Told(Eye, TEXT("nudged"));
		Eye->SetWorldLocationAndRotation(GetActorLocation(), GetActorQuat(), false, nullptr, ETeleportType::TeleportPhysics);
		Eye->SetWorldScale3D(FVector(3));
		Told(Eye, TEXT("back"));
		Eye->SetWorldTransform(Mount->GetComponentTransform());
		Told(Eye, TEXT("on its mount"));
	}
	if (Ticks == 2)
	{
		for (USceneComponent* One : Muzzles) Told(One, TEXT("a muzzle"));
		USceneComponent* const Which = Ticks % 2 == 0 ? Muzzles[1].Get() : Eye.Get();
		Which->SetRelativeRotation(FRotator(0, 0, 90));
		const FVector Up = Which->GetUpVector(), Right = Which->GetRightVector();
		const FTransform Its = Which->GetRelativeTransform();
		UE_LOG(LogTemp, Display, TEXT("rolled up is %.0f %.0f %.0f and right %.0f %.0f %.0f, %d %d"), Up.X, Up.Y, Up.Z, Right.X, Right.Y, Right.Z, Its.GetLocation() == Which->GetRelativeLocation(), Which->GetOwner() == this);
	}
	if (Ticks == 49 && Gate)
	{
		const FVector At = Gate->BellAt() - Gate->GetActorLocation(), Same = Gate->Bell->GetComponentLocation() - Gate->GetActorLocation();
		UE_LOG(LogTemp, Display, TEXT("another's bell is at %.0f %.0f %.0f, and %d"), At.X, At.Y, At.Z, At == Same);
	}
}
