#include "Stretcher.h"

AStretcher::AStretcher()
{
	Deck = CreateDefaultSubobject<UBoxComponent>(TEXT("Deck"));
	Deck->SetBoxExtent(FVector(200, 200, 10));
	Deck->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Deck;
	Ball = CreateDefaultSubobject<USphereComponent>(TEXT("Ball"));
	Ball->SetSphereRadius(40);
	Ball->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Ball->SetRelativeLocation(FVector(0, 0, 50));
	Ball->SetupAttachment(Deck);
	Pill = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Pill"));
	Pill->SetCapsuleSize(20, 60);
	Pill->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Pill->SetRelativeLocation(FVector(100, 0, 0));
	Pill->SetupAttachment(Ball);
	All = { Deck, Ball, Pill };
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Type = EPurrBodyType::Kinematic;
}

double AStretcher::Top(double X) const
{
	FHitResult Hit;
	const FVector At = GetActorLocation() + GetActorQuat().RotateVector(FVector(X, 0, 0));
	return Match::LineTrace(Hit, At + FVector(0, 0, 900), At - FVector(0, 0, 900)) ? Hit.Location.Z - At.Z : -1000;
}

void AStretcher::Say(const TCHAR* When)
{
	Seen = FVector(Top(0), Top(100), Top(190));
	float Radius = 0, Half = 0;
	Pill->GetScaledCapsuleSize(Radius, Half);
	UE_LOG(LogTemp, Display, TEXT("%s: %.0f at 0, %.0f at 100, %.0f at 190, %.0f at 380"), When, Top(0), Top(100), Top(190), Top(380));
	UE_LOG(LogTemp, Display, TEXT("%s, deck %s is %s, ball %.0f is %.0f at %s, pill %.0f %.0f is %.0f %.0f"), When, *Deck->GetUnscaledBoxExtent().ToString(), *Deck->GetScaledBoxExtent().ToString(),
		Ball->GetUnscaledSphereRadius(), Ball->GetScaledSphereRadius(), *Ball->GetRelativeLocation().ToString(), Pill->GetUnscaledCapsuleRadius(), Pill->GetUnscaledCapsuleHalfHeight(), Radius, Half);
}

void AStretcher::Step()
{
	Ticks++;
	if (Ticks == 2) Say(TEXT("made"));
	if (Ticks == 3)
	{
		Deck->SetBoxExtent(FVector(150, 200, 20));
		Ball->SetSphereRadius(Ball->GetUnscaledSphereRadius() + 20);
	}
	if (Ticks == 5) Say(TEXT("sized"));
	if (Ticks == 6)
	{
		Pill->SetCapsuleHalfHeight(10); // As tall as it's wide at least
		Pill->SetCapsuleRadius(30);
		Ball->SetRelativeLocation(FVector(0, 0, 150)); // And the pill with it
	}
	if (Ticks == 8) Say(TEXT("moved"));
	if (Ticks == 9 && bGrows) SetActorScale3D(FVector(2));
	if (Ticks == 11) Say(TEXT("grown"));
	if (Ticks == 12)
	{
		Deck->SetBoxExtent(FVector(200, 200, -5)); // Unreal has one of no size as 1
		Pill->SetCapsuleSize(20, 60);
		Ball->AddRelativeLocation(FVector(0, 0, -50));
	}
	if (Ticks == 14) Say(TEXT("again"));
	if (Ticks == 15) Ball->SetSphereRadius(FMath::Sqrt(-1.0f)); // No size at all, so it keeps the one it has
	if (Ticks == 24) Say(TEXT("last"));
}

ADucker::ADucker()
{
	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->SetCapsuleSize(30, 90);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	RootComponent = Capsule;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Type = EPurrBodyType::Kinematic;
}

void ADucker::Step()
{
	Ticks++;
	if (Ticks == 5)
	{
		Match::SetCapsuleHalfHeight(45);
		UE_LOG(LogTemp, Display, TEXT("ducked to %.0f, and its capsule to %.0f"), Match::CapsuleHalfHeight(), Capsule->GetUnscaledCapsuleHalfHeight());
	}
	if (Ticks == 7)
	{
		Capsule->SetCapsuleHalfHeight(80);
		UE_LOG(LogTemp, Display, TEXT("stands %.0f, straight for %.0f"), Match::CapsuleHalfHeight(), Capsule->GetScaledCapsuleHalfHeight_WithoutHemisphere());
	}
	if (Ticks == 20 && Other) Halve(Other->Deck);
	if (Ticks == 20) Halve(nullptr);
	if (Ticks == 22 && Other)
	{
		for (UPrimitiveComponent* One : Other->All)
			if (UBoxComponent* Box = Cast<UBoxComponent>(One)) { UE_LOG(LogTemp, Display, TEXT("of all it has, a box of %.0f"), Box->GetUnscaledBoxExtent().X); }
			else if (Cast<USphereComponent>(One)) { UE_LOG(LogTemp, Display, TEXT("of all it has, a ball")); }
	}
}

AHatchway::AHatchway()
{
	Rim = CreateDefaultSubobject<UBoxComponent>(TEXT("Rim"));
	Rim->SetBoxExtent(FVector(20, 100, 10));
	Rim->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Rim;
	Lid = CreateDefaultSubobject<UBoxComponent>(TEXT("Lid"));
	Lid->SetBoxExtent(FVector(50, 50, 10));
	Lid->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	Lid->SetRelativeLocation(FVector(100, 0, 0));
	Lid->SetupAttachment(Rim);
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->Type = EPurrBodyType::Kinematic;
}

void AHatchway::Begins()
{
	Lid->SetBoxExtent(FVector(50, 50, 40));
	Lid->SetRelativeLocation(FVector(300, 0, 0));
}

void AHatchway::Step()
{
	Ticks++;
	FHitResult Hit, Other;
	const FVector At = GetActorLocation() + FVector(300, 0, 500), Was = GetActorLocation() + FVector(100, 0, 500);
	if (Ticks != 3) return;
	const bool bThere = Match::LineTrace(Hit, At, At - FVector(0, 0, 900));
	UE_LOG(LogTemp, Display, TEXT("a lid is %d at 300, %.0f up, and %d at 100"), bThere, Hit.Location.Z - GetActorLocation().Z, Match::LineTrace(Other, Was, Was - FVector(0, 0, 900)));
}
