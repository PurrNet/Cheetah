// One Unreal builds a level whose match hides something and hosts it, and a second one joins: what it isn't shown isn't
// there, what the level has comes back as it was, and what it asks for is shown. -Secrets=<file>, which has the room's code

#include "PurrSecretsTest.h"

#include "Components/BoxComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/FileHelper.h"
#include "PurrBuild.h"
#include "PurrFiltersTest.h"
#include "PurrJoinTest.h"
#include "PurrMatch.h"
#include "PurrPassTest.h"
#include "PurrTestCheck.h"

ASafe::ASafe()
{
	Door = CreateDefaultSubobject<UBoxComponent>(TEXT("Door"));
	Door->SetCollisionProfileName(TEXT("BlockAll"));
	SetRootComponent(Door);
	Purse = CreateDefaultSubobject<UPurse>(TEXT("Purse"));
}

ACoach::ACoach()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	SetRootComponent(Box);
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
	Body->GravityScale = 0;
	Wheel = CreateDefaultSubobject<UPurrWheelComponent>(TEXT("Wheel"));
	Wheel->SetupAttachment(Box);
}

void ASafe::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Ticks++;
}

void ASafe::EndPlay(const EEndPlayReason::Type Why)
{
	Ends++;
	Super::EndPlay(Why);
}

template <typename T>
static T* Put(UWorld* World, const TCHAR* Name, const FVector& At, bool bBegins = true)
{
	FActorSpawnParameters How;
	How.Name = Name; // The same on both, as a level's Actors are
	T* Made = World->SpawnActor<T>(At, FRotator::ZeroRotator, How);
	if (bBegins)
	{
		Made->DispatchBeginPlay(); // Which no game mode does here, and till then it doesn't tick
	}
	return Made;
}

void CheckSecrets(UGameInstance* Game, UWorld* World, const FString& RoomFile, bool bJoins)
{
	ASafe* Open = Put<ASafe>(World, TEXT("Open"), FVector(100, 0, 0));
	ASafe* Secret = Put<ASafe>(World, TEXT("Secret"), FVector(200, 0, 0));
	AButler* Butler = Put<AButler>(World, TEXT("Butler"), FVector(300, 0, 0));
	Secret->bSecret = true;
	Secret->Code = 2;
	ACoach* Coach = Put<ACoach>(World, TEXT("Coach"), FVector(0, 2000, 500));
	Butler->Coach = Coach;
	Butler->Open = Open;
	Butler->Secret = Secret;
	ASafe* Late = Put<ASafe>(World, TEXT("Late"), FVector(400, 0, 0), !bJoins); // A game mode may wait, and the match not
	Late->bSecret = true;
	Butler->Late = Late;
	AActor* Lamp = World->SpawnActor<AActor>(); // On it, and Unreal's alone
	UBoxComponent* Bulb = NewObject<UBoxComponent>(Lamp);
	Lamp->SetRootComponent(Bulb);
	Bulb->RegisterComponent();
	Lamp->AttachToActor(Secret, FAttachmentTransformRules::KeepWorldTransform);
	Lamp->PrimaryActorTick.bCanEverTick = true;
	auto Sees = [](const ASafe* Safe) { return Safe->TryGetComponent<UPurse>() != nullptr; };
	ABall* Ball = Put<ABall>(World, TEXT("Ball"), FVector(500, 0, 0));
	Ball->Last.Speed = 7;
	Ball->Last.Shout = TEXT("ready");
	const FTrackers Trackers = PutTrackers(World);
	UPurrMatch* Match = Game->GetSubsystem<UPurrMatch>();
	if (!bJoins)
	{
		Check(FPurrBuild::Build(World) && Match->Start(FString()) && Match->Open(), TEXT("a match that hides something builds, and opens"));
		if (!Until(Match, 30, [&] { return !Match->GetRoom().IsEmpty(); }))
		{
			Check(false, TEXT("in a room"));
			return;
		}
		Check(Sees(Open) && Open->Purse->Gold == 100 && Secret->Code == 42, TEXT("the player who hosts has everything the match has"));
		FFileHelper::SaveStringToFile(Match->GetRoom(), *RoomFile);
		Until(Match, 200, [&] { return Butler->Asked == int32(EAsked::Leave) + 1; });
		Check(Butler->Asked == int32(EAsked::Leave) + 1 && Secret->Hides == 0 && Secret->Door->IsRegistered(), TEXT("and does what the other asks"));
		CheckPassed(Match, Ball);
		CheckFiltered(Trackers);
		Match->Stop();
		return;
	}

	FString Room;
	auto Asks = [&](EAsked What, TFunctionRef<bool()> Done)
	{
		Butler->SendCommand<&AButler::Ask>(What);
		return Until(Match, 20, Done);
	};
	Until(Match, 200, [&] { return FFileHelper::LoadFileToString(Room, *RoomFile, FFileHelper::EHashOptions::None, FILEREAD_Silent) && Room.Len() == 6; });
	Check(Match->Start(FString()) && Until(Match, 10, [&] { return Secret->Code == 42; }) && Sees(Open), TEXT("the second Unreal plays the same build, alone at first"));
	Match->Join(Room);
	Check(Until(Match, 60, [&] { return Match->GetState() == EPurrSessionState::Connected && !Match->IsServer() && Butler->Players == 2 && !Sees(Open); }),
		TEXT("in the other's match a component it isn't shown isn't there"));
	Check(IsValid(Open) && Open->Code == 40 && Open->Purse && Open->Purse->Gold == 1 && Open->Purse->Coins.IsEmpty(), TEXT("where its Actor is, and has nothing of what the match has"));
	Check(IsValid(Secret) && !Secret->Door->IsRegistered() && !Bulb->IsRegistered() && !Secret->IsActorTickEnabled() && !Butler->Secret, TEXT("a level's Actor it isn't shown rests, with what is on it"));
	Late->DispatchBeginPlay();
	Lamp->DispatchBeginPlay();
	Check(!Late->IsActorTickEnabled() && !Lamp->IsActorTickEnabled(), TEXT("and goes on resting where it begins to play only then"));
	Check(Asks(EAsked::ShowPurse, [&] { return Sees(Open); }) && Open->Purse->Gold == 100 && Open->Purse->Coins == TArray<int32>{ 5 }, TEXT("shown the component, it has what's in it"));
	Check(Asks(EAsked::HidePurse, [&] { return !Sees(Open); }) && Open->Purse->Gold == 1 && Open->Purse->Coins.IsEmpty(), TEXT("and nothing again once it's hidden"));

	const int32 Shows = Secret->Shows;
	Check(Asks(EAsked::ShowSecret, [&] { return Secret->Door->IsRegistered(); }) && Secret->Code == 42 && Bulb->IsRegistered() && Secret->IsActorTickEnabled() && Butler->Secret == Secret,
		TEXT("shown the level's own, it's back as the level has it"));
	Check(Late->IsActorTickEnabled() && Lamp->IsActorTickEnabled(), TEXT("and those that began meanwhile tick from then on"));
	Check(Secret->Shows == Shows + 1 && !Sees(Secret), TEXT("and hears so, with its purse a secret still"));

	Check(Asks(EAsked::HideOpen, [&] { return !Open->Door->IsRegistered(); }) && Open->Hides == 1 && Open->Ends == 0 && !Butler->Open, TEXT("one it no longer sees hears so and rests"));
	Check(Asks(EAsked::ShowOpen, [&] { return Open->Door->IsRegistered(); }) && Open->GetActorLocation().Equals(FVector(100, 0, 0), 0.01), TEXT("and comes back where it was"));

	auto Other = [&]() -> ASafe*
	{
		for (TActorIterator<ASafe> It(World); It; ++It)
		{
			if (*It != Open && *It != Secret && *It != Late) return *It;
		}
		return nullptr;
	};
	Check(Asks(EAsked::MakeOne, [&] { return Other() && Other()->Code == 40 && !Sees(Other()); }), TEXT("one the match spawns comes with its purse hidden"));
	Check(Asks(EAsked::HideMade, [&] { return !Other(); }), TEXT("and goes when it's hidden"));
	Check(Asks(EAsked::ShowMade, [&] { return Other() && Other()->Shows == 1; }), TEXT("and another stands for it when it's shown"));
	TWeakObjectPtr<ASafe> Left = Open;
	Check(Asks(EAsked::DestroyOpen, [&] { return !Left.IsValid(); }), TEXT("a level's Actor that the match destroys is destroyed, and doesn't rest"));
	const auto Buoy = [&](int32 Chunk)
	{
		for (TActorIterator<ABuoy> It(World); It; ++It)
		{
			if (It->Chunk.At.X == Chunk) return true;
		}
		return false;
	};
	Check(Butler->Buoys == 2 && Buoy(62) && !Buoy(0), TEXT("of an endless world it has the chunk around its own, and not the other player's"));
	Check(Asks(EAsked::Row, [&] { return Buoy(0) && !Buoy(62); }) && Butler->Buoys == 2, TEXT("and beside the other it has theirs, and no more the one it left"));
	Check(Asks(EAsked::HideCoaches, [&] { return !Coach->Wheel->IsRegistered() && !Butler->Hired; }) && !Butler->Coach && !Butler->Spare, TEXT("a car it isn't shown rests or goes, with its wheel"));
	const auto Steers = [](const ACoach* One) { return One && One->Wheel->IsRegistered() && FMath::IsNearlyEqual(One->Wheel->GetSteerAngle(), 20.0f, 0.01f); };
	Check(Asks(EAsked::ShowCoaches, [&] { return Steers(Coach) && Steers(Butler->Hired) && Butler->Spare == Butler->Hired->Wheel; }) && Butler->Coach == Coach,
		TEXT("and shown again, each has its wheel as the match has it"));
	CheckPassing(Match, Ball);
	CheckFilters(Match, Trackers);
	Asks(EAsked::Leave, [&] { return Butler->Asked == int32(EAsked::Leave) + 1; });
	Match->Leave();
	Until(Match, 1, [] { return false; });
	Match->Stop();
}
