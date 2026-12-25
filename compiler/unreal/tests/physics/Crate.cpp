#include "Crate.h"
#include "Components/BoxComponent.h"

ACrate::ACrate()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(50));
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

ALift::ALift()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(150, 150, 20));
	Box->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	RootComponent = Box;
}

void ACrate::Step()
{
	Ticks++;
	if (Ticks == 60)
	{
		UE_LOG(LogTemp, Display, TEXT("at rest %.0f moving %d"), GetActorLocation().Z, Body->GetPhysicsLinearVelocity().Size() > 1);
		Body->AddImpulse(FVector(0, 0, 500 * Body->GetMass()));
	}
	if (Ticks == 61)
	{
		UE_LOG(LogTemp, Display, TEXT("thrown %d"), Body->GetPhysicsLinearVelocity().Z > 450);
		Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Body->SetEnableGravity(false);
		Body->SetPhysicsAngularVelocityInDegrees(FVector(0, 0, 90));
		SetActorLocation(FVector(0, 0, 400));
	}
	if (Ticks == 63) UE_LOG(LogTemp, Display, TEXT("put %.0f turning %.0f"), GetActorLocation().Z, Body->GetPhysicsAngularVelocityInDegrees().Z);
}

void ACrate::Land(const FTouched& Touch)
{
	Touches++;
	UE_LOG(LogTemp, Display, TEXT("crate touched at %d, an Actor %d, a sensor %d"), Ticks, Touch.Other != nullptr, Touch.bSensor);
}

void ACrate::Bump(const FHit& Hit)
{
	UE_LOG(LogTemp, Display, TEXT("crate hit at %d, an Actor %d, at %.0f, pushed %.0f, at %.0f a second"), Ticks, Hit.Other != nullptr, Hit.ImpactPoint.Z, Hit.ImpactNormal.Z,
		Hit.Speed);
}

void ACrate::Late()
{
	if (Ticks == 5) UE_LOG(LogTemp, Display, TEXT("the tick's methods saw %d before them and %d after"), Seen, Ticks);
}

void ACrate::Stepped()
{
	Steps++;
	if (Steps == 1) UE_LOG(LogTemp, Display, TEXT("after the first step it falls at %.0f"), -Body->GetPhysicsLinearVelocity().Z);
}

void ALift::Rise()
{
	Ticks++;
	if (Ticks == 3 && Drops) Match::Spawn(Drops, FVector(300, 0, 200));
	if (Ticks == 110)
	{
		FHitResult Hit;
		if (Match::LineTrace(Hit, FVector(300, 0, 1000), FVector(300, 0, -1000))) Top = Hit.ImpactPoint.Z;
	}
	if (Ticks == 59)
	{
		FHitResult Hit;
		if (Looks(Hit) && Hit.GetActor() == Crate) UE_LOG(LogTemp, Display, TEXT("sees the crate at %.0f, %.0f away, facing %.0f"), Hit.ImpactPoint.Z, Hit.Distance, Hit.ImpactNormal.Z);
		if (Match::LineTrace(Hit, FVector(0, 0, 1000), FVector(0, 0, -1000), Crate)) UE_LOG(LogTemp, Display, TEXT("past it the floor at %.0f, an Actor %d"), Hit.ImpactPoint.Z, Hit.GetActor() != nullptr);
		if (!Match::LineTrace(Hit, FVector(0, 0, 1000), FVector(0, 0, -1000), nullptr, ECC_Camera)) UE_LOG(LogTemp, Display, TEXT("and nothing blocks the camera"));
		if (Match::SphereTrace(Hit, FVector(70, 0, 1000), FVector(70, 0, -1000), 30)) UE_LOG(LogTemp, Display, TEXT("a ball stops at %.0f"), Hit.Location.Z);
	}
	if (Ticks == 60)
	{
		TArray<ASimulatedActor*> All;
		TArray<ALift*> Lifts;
		if (Match::SphereOverlapActors(Near, FVector(0, 0, 130), 35)) UE_LOG(LogTemp, Display, TEXT("a ball finds %d crate, ours %d"), Near.Num(), Near[0] == Crate);
		if (!Match::SphereOverlapActors(Near, FVector(0, 0, 200), 35) && Near.Num() == 0) UE_LOG(LogTemp, Display, TEXT("and none higher up"));
		Match::BoxOverlapActors(All, FVector(0, 0, 60), FVector(10, 10, 100));
		const bool bOther = Match::BoxOverlapActors(Lifts, FVector(0, 0, 60), FVector(10, 10, 100), this);
		UE_LOG(LogTemp, Display, TEXT("a box finds %d Actors, and %d lifts past this one"), All.Num(), bOther ? Lifts.Num() : 0);
	}
	if (Ticks == 70) Crate->Kick(FVector(0, 600, 0));
	if (Ticks == 71) UE_LOG(LogTemp, Display, TEXT("kicked %.0f"), Crate->Body->GetPhysicsLinearVelocity().Y);
	if (Ticks > 80 && Ticks <= 110) AddActorWorldOffset(FVector(0, 0, 10));
	if (Ticks == 111) UE_LOG(LogTemp, Display, TEXT("lifted to %.0f"), GetActorLocation().Z);
}

void ALift::Enter(const FTouched& Touch)
{
	if (Cast<ACrate>(Touch.Other)) Entered++;
	UE_LOG(LogTemp, Display, TEXT("lift entered by %s"), Cast<ACrate>(Touch.Other) ? TEXT("the crate") : TEXT("another"));
}

void ALift::Leave(const FParted& Touch)
{
	UE_LOG(LogTemp, Display, TEXT("lift left at %d"), Ticks);
}

void APod::Drift()
{
	Ticks++;
	if (!Other) return;
	if (Ticks == 30) SetActorLocation(FVector(9000, 0, 500));
	if (Ticks == 40) UE_LOG(LogTemp, Display, TEXT("two pods each entered %d and %d, left %d and %d"), Entered, Other->Entered, Left, Other->Left);
}
