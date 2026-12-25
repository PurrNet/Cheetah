#include "Guard.h"

#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "Packed.h"
#include "PurrMatch.h"

void UPackedGuard::GetClientPayload_Implementation()
{
	const UGameInstance* Game = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	SendPayload(Game ? Game->GetSubsystem<UPackedJoin>()->Says : FString());
}

void UPackedGuard::ValidateClientPayload_Implementation(const FString& Payload, FJoiningPlayer Player)
{
	if (!Word.IsEmpty() && Payload == Word) Accept(Player, TEXT("ann"));
	else Deny(Player, Payload + TEXT(" isn't the word"));
}

int32 UPackedJoin::Port()
{
	return FCString::Atoi(*FPlatformMisc::GetEnvironmentVariable(TEXT("PURR_PACK_JOIN")));
}

void UPackedJoin::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// As a game that needs a key the machine hasn't
	if (!FPlatformMisc::GetEnvironmentVariable(TEXT("PURR_PACK_SHUT")).IsEmpty()) FPlatformMisc::RequestExitWithStatus(true, 3);
	if (!Port() || IsRunningCommandlet()) return;
	Collection.InitializeDependency<UPurrMatch>();
	GetGameInstance()->GetSubsystem<UPurrMatch>()->OnDisconnected.AddDynamic(this, &UPackedJoin::Hear);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPackedJoin::Go));
}

bool UPackedJoin::Go(float)
{
	const UPurrMatch* Match = GetGameInstance()->GetSubsystem<UPurrMatch>();
	if (Says.IsEmpty() && Match->GetTick() > 10)
	{
		Began = FPlatformTime::Seconds();
		Join(TEXT("wrong"));
	}
	const bool bIn = Says == TEXT("sesame") && Match->GetState() == EPurrSessionState::Connected && !Match->IsServer() && Match->GetTick() > 60;
	if (bIn || (Began && FPlatformTime::Seconds() > Began + 60))
	{
		APacked::Say(bIn ? TEXT("in\n") : TEXT("not in\n"));
		FPlatformMisc::RequestExit(false);
		return false;
	}
	return true;
}

void UPackedJoin::Join(const TCHAR* Word)
{
	Says = Word;
	GetGameInstance()->GetSubsystem<UPurrMatch>()->ConnectTo(TEXT("127.0.0.1/0"), Port());
}

void UPackedJoin::Hear(EPurrDisconnectReason Reason, const FString& Message)
{
	if (Reason != EPurrDisconnectReason::Denied) return;
	APacked::Say(Message + TEXT("\n"));
	if (Says == TEXT("wrong")) Join(TEXT("sesame"));
}
