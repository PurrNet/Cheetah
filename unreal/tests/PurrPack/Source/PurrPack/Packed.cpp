#include "Packed.h"

#include "Components/BoxComponent.h"
#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Guard.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "PurrMatch.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, PurrPack, "PurrPack");

APacked::APacked()
{
	PrimaryActorTick.bCanEverTick = true;
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(50));
	Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

void APacked::Count()
{
	Ticks++;
	// A tag worked out, so each of the match's Actors has a list of its tags
	if (Ticks == 1 && Number) Tags.Add(FName(*FString::Printf(TEXT("Level%d"), Number)));
	if (Ticks == 5 && Drops)
	{
		ASimulatedActor* One = Match::Spawn(Drops, FVector(400, 0, 200));
		One->Tags.Add(FName(*FString::Printf(TEXT("From%d"), Number)));
	}
}

void APacked::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bAsked && Number && !UPackedJoin::Port())
	{
		bAsked = true;
		GetGameInstance()->GetSubsystem<UPurrMatch>()->Start(FString());
	}
	const bool bLate = GetWorld()->GetTimeSeconds() > 20; // No match to count for it: says so, and ends
	if (bSaid || (Ticks < 90 && !bLate) || !Number || UPackedJoin::Port()) return;
	bSaid = true;
	int32 Others = 0;
	auto Its = [](const AActor* Of) { return FString::JoinBy(Of->Tags, TEXT(" "), [](FName Tag) { return Tag.ToString(); }); };
	FString Tagged = Its(this);
	for (TActorIterator<ASimulatedActor> It(GetWorld()); It; ++It)
	{
		if (*It == this || !FMath::IsNearlyEqual(It->GetActorLocation().Z, 50.0, 1.0)) continue;
		Others++;
		if (It->Tags.Num()) Tagged += TEXT(", ") + Its(*It);
	}
	Say(FString::Printf(TEXT("level %d at %.0f, %d beside it%s: %s\n"), Number, GetActorLocation().Z, Others, bLate ? TEXT(", with no match") : TEXT(""), *Tagged));
	if (Number == 1 && !bLate) GetGameInstance()->GetSubsystem<UPackedTravel>()->Go();
	else if (Number == 2 && !bLate) GetGameInstance()->GetSubsystem<UPackedTravel>()->Again();
	else FPlatformMisc::RequestExit(false);
}

void APacked::Say(const FString& Line)
{
	FFileHelper::SaveStringToFile(Line, *FPlatformMisc::GetEnvironmentVariable(TEXT("PURR_PACK_SAID")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

void UPackedTravel::Go()
{
	UGameplayStatics::OpenLevel(GetGameInstance(), TEXT("Second"));
}

void UPackedTravel::Again()
{
	GetGameInstance()->GetSubsystem<UPurrMatch>()->Leave();
	const double Until = FPlatformTime::Seconds() + 20;
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this, Until, bAsked = false, bStarted = false](float) mutable
	{
		UPurrMatch* Match = GetGameInstance()->GetSubsystem<UPurrMatch>();
		if (!bAsked && Match->GetState() == EPurrSessionState::Offline)
		{
			bAsked = true;
			bStarted = Match->Start(FString());
		}
		const bool bPlays = bStarted && Match->GetState() == EPurrSessionState::Connected && Match->IsServer() && Match->GetTick() > 5;
		if (!bPlays && FPlatformTime::Seconds() < Until) return true;
		APacked::Say(bPlays ? TEXT("again\n") : bAsked ? TEXT("not again\n") : TEXT("never left\n"));
		FPlatformMisc::RequestExit(false);
		return false;
	}));
}
