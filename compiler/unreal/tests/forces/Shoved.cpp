#include "Shoved.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"

AShoved::AShoved()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(50));
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

void AShoved::Pushed()
{
	Ticks++;
	const FVector At = GetActorLocation();
	const bool bNow = Ticks == 5;
	switch (Which)
	{
	case 1: // At its middle, which turns nothing, and at its top, which does
		if (bNow) Body->AddImpulseAtLocation(FVector(2000, 0, 0), At);
		if (Ticks == 7) Body->AddImpulseAtLocation(FVector(2000, 0, 0), At + FVector(0, 0, 50));
		break;
	case 2: // For half a second, by a force and by what it speeds up
		if (Ticks >= 5 && Ticks < 35) Body->AddForceAtLocation(FVector(0, 4000, 0), At);
		break;
	case 3:
		if (Ticks >= 5 && Ticks < 35) Body->AddForce(FVector(0, 200, 0), true);
		break;
	case 4: // About its z, by what it weighs and by how fast
		if (bNow) Body->AddAngularImpulseInDegrees(FVector(0, 0, 90 * 20 * 1666.6667f));
		break;
	case 5:
		if (bNow) Body->AddAngularImpulseInDegrees(FVector(0, 0, 90), true);
		if (Ticks >= 7) Body->AddTorqueInDegrees(FVector(0, 0, 60), true);
		break;
	case 6: // What it weighs from now on, and by its shapes again
		if (bNow) Body->SetMassOverrideInKg(40);
		if (Ticks == 7) UE_LOG(LogTemp, Display, TEXT("6 weighs %.0f"), Body->GetMass());
		if (Ticks == 7) Body->SetMassOverrideInKg(40, false);
		if (Ticks == 9) UE_LOG(LogTemp, Display, TEXT("6 weighs %.0f by its shapes"), Body->GetMass());
		break;
	case 7: // Weighs at its bottom: a push at its middle turns it now
		if (bNow) Body->SetCenterOfMass(FVector(0, 0, -40));
		if (Ticks == 7) UE_LOG(LogTemp, Display, TEXT("7 weighs %.0f under its middle"), At.Z - Body->GetCenterOfMass().Z);
		if (Ticks == 7) Body->AddImpulseAtLocation(FVector(2000, 0, 0), At);
		break;
	case 8: // Blown by itself, and told how fast its far side goes
		if (bNow) Body->AddRadialImpulse(From, 400, 2000, RIF_Constant);
		if (Ticks == 7) Body->SetPhysicsAngularVelocityInRadians(FVector(0, 0, 2));
		if (Ticks == 9) UE_LOG(LogTemp, Display, TEXT("8's far side goes at %s"), *Body->GetPhysicsLinearVelocityAtPoint(At + FVector(50, 0, 0)).ToString());
		break;
	case 9: // A balloon and a stone, let go of once: each falls as before, by its Gravity Scale
	case 10:
		Body->SetEnableGravity(!(Ticks >= 5 && Ticks < 10));
		if (Ticks == 10) Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
		if (Ticks == 7) UE_LOG(LogTemp, Display, TEXT("%d falls %d"), Which, Body->IsGravityEnabled());
		break;
	case 14: // Caught as it flies and turns, it stands still, and still does once it's let go of
		if (bNow) Body->SetPhysicsLinearVelocity(FVector(300, 0, 0));
		if (bNow) Body->SetPhysicsAngularVelocityInDegrees(FVector(0, 0, 90));
		if (Ticks == 20) Body->SetSimulatePhysics(false);
		if (Ticks == 20 || Ticks == 30) UE_LOG(LogTemp, Display, TEXT("14 at %.0f"), At.X);
		if (Ticks == 30) Body->SetSimulatePhysics(true);
		break;
	case 15: // One that code moves goes on: it wasn't simulating
		if (bNow) Body->SetPhysicsLinearVelocity(FVector(0, 0, 60));
		if (Ticks == 9) Body->SetCenterOfMass(FVector(0, 0, -10));
		if (Ticks == 7 || Ticks == 11) UE_LOG(LogTemp, Display, TEXT("15 weighs %.0f, %.0f over where it is"), Body->GetMass(), Body->GetCenterOfMass().Z - At.Z);
		Body->SetSimulatePhysics(false);
		break;
	default:
		break;
	}
}

void AShoved::Said()
{
	if (Ticks != 40) return;
	const FVector Is = Goes(), Turn = Turns();
	UE_LOG(LogTemp, Display, TEXT("%d goes at %.0f %.0f %.0f, turning %.0f %.0f %.0f"), Which, Is.X, Is.Y, Is.Z, Turn.X, Turn.Y, Turn.Z);
}

void ABlast::Blow()
{
	Ticks++;
	Blows(Near);
	Blows(Far);
	Blows(Past);
}

void ABlast::Blows(AShoved* At) const
{
	const FVector From = GetActorLocation();
	if (Ticks == 5) At->Body->AddRadialImpulse(From, 400, 2000, ERadialImpulseFalloff::RIF_Linear);
	if (Ticks == 41)
	{
		UE_LOG(LogTemp, Display, TEXT("%d is blown at %.0f"), At->Which, At->Goes().Size());
		At->Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
		At->Body->AddRadialImpulse(From, 4000, 100, RIF_Constant, true);
	}
	if (Ticks == 43)
	{
		UE_LOG(LogTemp, Display, TEXT("%d at %.0f, whatever it weighs"), At->Which, At->Goes().Size());
		At->Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
	}
	if (Ticks >= 44 && Ticks < 74) At->Body->AddRadialForce(From, 4000, 100, RIF_Constant, true);
	// By what it weighs, where bAccelChange says so
	if (Ticks >= 75 && Ticks < 105) At->Body->AddRadialForce(From, 4000, 1000, RIF_Constant, At->Which < 0);
	if (Ticks == 75 || Ticks == 106) UE_LOG(LogTemp, Display, TEXT("%d is drawn out at %.0f"), At->Which, At->Goes().Size());
	if (Ticks == 106) At->Body->SetSimulatePhysics(false);
	if (Ticks == 107) At->Body->SetSimulatePhysics(true);
	if (Ticks == 107) At->Body->SetEnableGravity(true);
	if (Ticks == 108) At->Body->SetEnableGravity(At == Far);
	if (Ticks == 120) UE_LOG(LogTemp, Display, TEXT("%d, stopped and let go of, falls at %.0f"), At->Which, At->Goes().Size());
}

void ATaker::Take()
{
	Ticks++;
	if (Ticks == 5)
	{
		Next()->Body->SetEnableGravity(Ticks > 0);
		Match::Spawn<AShoved>(FVector(0, 20000, 0))->Body->SetEnableGravity(Ticks > 0);
		All[1]->FindComponentByClass<UPurrBodyComponent>()->SetEnableGravity(true);
		All[1]->FindComponentByClass<UPurrBodyComponent>()->SetCenterOfMass(FVector(0, 0, -20));
	}
	if (Ticks != 7) return;
	int32 There = 0;
	for (TActorIterator<AShoved> It(GetWorld()); It; ++It) There++;
	UE_LOG(LogTemp, Display, TEXT("asked for %d, and %d are there. 17 weighs %.0f under its middle"), Asked, There, All[1]->GetActorLocation().Z - All[1]->Body->GetCenterOfMass().Z);
}
