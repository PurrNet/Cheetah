#include "Hero.h"

#include "Components/TextRenderComponent.h"

// This machine's: simulated code never reads it
static TAutoConsoleVariable<int32> CVarShow(TEXT("hero.Show"), 1, TEXT("Shows it"));

FString ALocalHud::LastLabel;
void ALocalHud::SetLabel(const FString& Text, bool bOn) { LastLabel = bOn ? Text : FString(); }
void AHero::SetFov(float Value) { LocalFov = Value; }

AHero::AHero()
	: Super()
{
	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
}

void AHero::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (UWorld* World = GetWorld(); World && CVarShow.GetValueOnGameThread()) Label->SetText(FText::AsNumber(Hp));
	Flash -= DeltaSeconds;
}

int32 AHero::Ended = 0;
int32 AHero::Rings = 0;

void AHero::BeginPlay()
{
	Super::BeginPlay();
	bBegan = true;
}

void AHero::EndPlay(const EEndPlayReason::Type Reason)
{
	Ended++;
	Super::EndPlay(Reason);
}

void AHero::ShowHit(const FDamage& D)
{
	Seen += D.Amount;
	HitBy = D.From;
}

void AHero::Score(const FDamage& D) { Scored += D.Amount; }

// What Hurt calls, which the match sends and Unreal runs
void AHero::PlayHit(int32 Amount, AHero* From, const FString& Said, int32 Times)
{
	Played += Amount * Times;
	PlayedBy = From;
	PlayedSaid = Said;
}

void AHero::PlayScore(int32 Amount) { PlayedSure += Amount; }
void AHero::Rang(int32 Amount) { Rings += Amount; }
void AHero::Greet(FPlayerID Player) { Greeted = Player.Number; }
void AHero::WelcomeBack(FPlayerID Player, bool bRejoined) { if (bRejoined) Greeted = -Player.Number; }
void AHero::EndRound() { Rounds++; }

#include "Hero.inl"

void AHero::Count()
{
	int32 Total = 0;
	for (int32 I = 0; I < Hits.Num(); ++I)
	{
		if (Hits[I] == 2) continue;
		Total += Hits[I];
	}
	for (const FVector& At : Trail) Total += FMath::FloorToInt(At.Z);
	for (AHero* Other : Match::FindAll<AHero>())
	{
		if (Other == this) continue;
		if (FVector::Dist(Other->GetActorLocation(), GetActorLocation()) < Reach(2)) Rival = Other;
		Other->Heal(1);
		Other->Pouch.Coins -= 1;
		Other->Send(FDamage{.Amount = 1, .From = this});
	}
	if (Rival)
	{
		Total += Rival->Hp;
		if (Rival->IsDown()) Rival = nullptr;
	}
	if (AHero* Same = Cast<AHero>(Rival)) Same->Push(FVector::UpVector);
	int32 Left = 3;
	do { Left--; } while (Left > 0);
	while (Total > 1000) Total /= 2;
	switch (Stance)
	{
	case EStance::Standing:
	case EStance::Running:
		Pouch.Coins = Total * 0.5f;
		break;
	default:
		break;
	}
	if (Hits.Num() > 8) Hits.RemoveAt(0);
	Trail.Add(GetActorLocation());
	Trail.Last().Z = 5;
	if (Trail.Num() > 4) Trail.Empty();
	if (Match::Tick() % 600 == 0) Match::Send(FRoundOver{.Round = Match::Tick() / 600});
	Aim = FQuat(FVector::UpVector, FMath::DegreesToRadians(Match::FRandRange(0, 90)));
}

void AHero::Setup()
{
	Hits = {1, 2};
	bReady = true;
	Pouch.From = GetActorLocation();
}

void AHero::Hurt(const FDamage& D)
{
	Hp -= D.Amount;
	Hits.Add(D.Amount);
	PlayHit(D.Amount, D.From, TEXT("ow"));
	PlayScore(D.Amount);
	AHero::Rang(D.Amount);
	if (D.From != nullptr && IsValid(D.From)) D.From->Heal(D.Amount * 2);
	if (IsDown()) Destroy();
}

void AHero::Reset()
{
	Hp = FullHealth;
	SetActorLocation(Pouch.From);
}

// Somebody new starts afresh, and who comes back goes on
void AHero::Resume(FPlayerID Player, bool bRejoined)
{
	if (!bRejoined && OwnerId == Player) Hp = 100;
}

void AHero::Joined(FPlayerID Player)
{
	if (OwnerId == FPlayerID()) GiveOwnership(Player);
}

void AHero::Restart(FPlayerID Sender, int32 Health)
{
	if (Sender != OwnerId) return;
	if (Health > 10) Health = 10;
	Hp = Health;
}

void AHero::SetTitle(const FString& To)
{
	Title = To.IsEmpty() ? TEXT("Hero") : To;
	Title = FString::Printf(TEXT("%s (%d%%)"), *Title, Hp);
}

void AHero::Heal(int32 By)
{
	if (By > 5) By = 5;
	Hp = FMath::Clamp(Hp + By, 0, FullHealth);
}

float AHero::Reach(float Scale) const
{
	return Speed * Scale * 0.1;
}

void AHero::Push(const FVector& By)
{
	SetActorLocation(GetActorLocation() + By);
	Heal(0);
}

void ATimed::Age()
{
	Life--;
	if (Life <= 0) Destroy();
}

void ABullet::Fly()
{
	AddActorWorldOffset(GetActorForwardVector() * Speed * Match::DeltaTime());
	if (IsOld()) Speed *= 0.5;
}
