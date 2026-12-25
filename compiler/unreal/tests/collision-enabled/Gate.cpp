#include "Gate.h"

AFaller::AFaller()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(50));
	Box->SetCollisionProfileName(TEXT("PhysicsActor"));
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

void AFaller::Step()
{
	Ticks++;
	if (Ticks == 28 || Ticks == 58 || Ticks == 88 || Ticks == 120) UE_LOG(LogTemp, Display, TEXT("%s is at %.0f at %d, %.0f kg"), *Named, GetActorLocation().Z, Ticks, Body->GetMass());
}

ABridge::ABridge()
{
	Left = CreateDefaultSubobject<UBoxComponent>(TEXT("Left"));
	Left->SetBoxExtent(FVector(100, 100, 10));
	Left->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Left;
	UBoxComponent* Right = CreateDefaultSubobject<UBoxComponent>(TEXT("Right"));
	Right->SetBoxExtent(FVector(100, 100, 10));
	Right->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Right->SetRelativeLocation(FVector(300, 0, 0));
	Right->SetupAttachment(Left);
	Rights.Add(Right);
	Eye = CreateDefaultSubobject<UBoxComponent>(TEXT("Eye"));
	Eye->SetBoxExtent(FVector(100, 100, 50));
	Eye->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Eye->SetRelativeLocation(FVector(0, 0, 60));
	Eye->SetupAttachment(Left);
	Looks = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Looks"));
	Looks->SetupAttachment(Left);
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Type = EPurrBodyType::Kinematic;
}

void ABridge::Say(const TCHAR* When) const
{
	FHitResult Hit;
	const bool bLeft = Match::LineTrace(Hit, GetActorLocation() + FVector(90, 0, 30), GetActorLocation() + FVector(90, 0, -30));
	const bool bRight = Match::LineTrace(Hit, GetActorLocation() + FVector(390, 0, 30), GetActorLocation() + FVector(390, 0, -30));
	const bool bPawn = Match::LineTrace(Hit, GetActorLocation() + FVector(90, 0, 30), GetActorLocation() + FVector(90, 0, -30), nullptr, ECC_Pawn);
	UE_LOG(LogTemp, Display, TEXT("bridge %s: a trace meets left %d right %d, on %d %d, stops %d, asked %d, by Pawns %d"), When, bLeft, bRight, Left->IsCollisionEnabled(), Rights[0]->IsCollisionEnabled(),
		Left->IsPhysicsCollisionEnabled(), Left->IsQueryCollisionEnabled(), bPawn);
}

void ABridge::Step()
{
	Ticks++;
	if (Ticks == 25) Say(TEXT("whole"));
	if (Ticks == 30)
	{
		for (UPrimitiveComponent* One : Rights) One->SetCollisionEnabled(ECollisionEnabled::NoCollision); // Its crate falls through
		Eye->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (Ticks == 35) Say(TEXT("half"));
	if (Ticks == 40) Eye->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	if (Ticks == 60)
	{
		Was = Left->GetCollisionEnabled();
		Left->SetCollisionEnabled(Was == ECollisionEnabled::QueryAndPhysics ? ECollisionEnabled::QueryOnly : ECollisionEnabled::PhysicsOnly);
	}
	if (Ticks == 65) Say(TEXT("only asked"));
	if (Ticks == 70)
	{
		Left->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
		Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block); // It's still found by no trace
	}
	if (Ticks == 75) Say(TEXT("only stops"));
	if (Ticks == 80) SetActorEnableCollision(false);
	if (Ticks == 81) Say(TEXT("all off"));
	if (Ticks == 82) SetActorEnableCollision(true);
	if (Ticks == 85) Left->SetCollisionEnabled(Was);
	if (Ticks == 95) Say(TEXT("again"));
}

void ASwitchman::Turn(UPrimitiveComponent* What, bool bOn)
{
	if (What) What->SetCollisionEnabled(bOn ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

void ASwitchman::Pull()
{
	Ticks++;
	if (Ticks == 90 && Bridge) Turn(Bridge->Rights[0], true);
	if (Ticks == 90) Turn(nullptr, true);
	if (Ticks == 91 && Bridge->Left->GetOwner() == Bridge) UE_LOG(LogTemp, Display, TEXT("lever turned the right on: %d"), Bridge->Rights[0]->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics);
}

ATrapdoor::ATrapdoor()
{
	UBoxComponent* Rim = CreateDefaultSubobject<UBoxComponent>(TEXT("Rim"));
	Rim->SetBoxExtent(FVector(20, 100, 10));
	Rim->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Rim;
	Lid = CreateDefaultSubobject<UBoxComponent>(TEXT("Lid"));
	Lid->SetBoxExtent(FVector(100, 100, 10));
	Lid->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Lid->SetRelativeLocation(FVector(200, 0, 0));
	Lid->SetupAttachment(Rim);
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Type = EPurrBodyType::Kinematic;
}
