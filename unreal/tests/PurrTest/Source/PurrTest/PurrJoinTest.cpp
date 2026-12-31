// Two Unreals in one match, the one that hosts checking who joins: -Room2=<file> has the room's code from one to the other

#include "PurrJoinTest.h"

#include "Containers/Ticker.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PurrBuild.h"
#include "PurrDrifter.h"
#include "PurrNetSite.h"
#include "PurrPacketsTest.h"
#include "PurrSettings.h"
#include "PurrTestCheck.h"
#include "UObject/StrongObjectPtr.h"

FString UWordAuthenticator::Word;
int32 UWordAuthenticator::Let = 0;
int32 UWordAuthenticator::Not = 0;

static void Later(TFunction<void()> What)
{
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([What = MoveTemp(What)](float) { What(); return false; }), 0.1f);
}

void UWordAuthenticator::GetClientPayload_Implementation()
{
	Later([this]
	{
		if (Word.IsEmpty())
		{
			FailPayload(TEXT("Say a word, then join."));
		}
		else
		{
			SendPayload(Word);
		}
	});
}

void UWordAuthenticator::ValidateClientPayload_Implementation(const FString& Payload, FJoiningPlayer Player)
{
	Later([this, Payload, Player]
	{
		if (Payload == TEXT("host"))
		{
			Accept(Player, TEXT("player-host"));
		}
		else if (Payload == TEXT("sesame"))
		{
			Let++;
			Accept(Player, TEXT("player-1"));
		}
		else
		{
			Not++;
			Deny(Player, Payload + TEXT(" isn't the word. Schönen Tag!"));
		}
	});
}

void UPurrLobby::Follow(UPurrMatch* InMatch)
{
	Match = InMatch;
	InMatch->OnConnected.AddDynamic(this, &UPurrLobby::Connected);
	InMatch->OnDisconnected.AddDynamic(this, &UPurrLobby::Gone);
	InMatch->OnRoomChanged.AddDynamic(this, &UPurrLobby::Room);
	InMatch->OnPlayerJoined.AddDynamic(this, &UPurrLobby::Joined);
	InMatch->OnPlayerLeft.AddDynamic(this, &UPurrLobby::Left);
	InMatch->OnHostChanged.AddDynamic(this, &UPurrLobby::Host);
}

FPurrSessionDone UPurrLobby::Awaits()
{
	Result.Reset();
	return FPurrSessionDone::CreateWeakLambda(this, [this](const FPurrSessionResult& Its)
	{
		Result = Its;
		Say(Its.bOk ? TEXT("in ") + Its.Room : FString::Printf(TEXT("failed %d: %s"), int32(Its.Reason), *Its.Message));
	});
}

void UPurrLobby::Connected()
{
	Say(FString::Printf(TEXT("connected with %d"), Match->GetPlayers().Num()));
}

void UPurrLobby::Say(const FString& Line)
{
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      lobby: %s"), *Line);
	Said.Add(Line);
}

void UPurrListener::Hear(EPurrDisconnectReason Reason, const FString& Message)
{
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      left: %d \"%s\""), int32(Reason), *Message);
	Heard.Emplace(Reason, Message);
}

bool Until(UPurrMatch* Match, double Seconds, TFunctionRef<bool()> Done)
{
	for (const double End = FPlatformTime::Seconds() + Seconds; !Done(); )
	{
		if (FPlatformTime::Seconds() > End)
		{
			return false;
		}
		FPlatformProcess::Sleep(0.01f);
		FTSTicker::GetCoreTicker().Tick(0.01f);
		Match->Advance(0.01f);
	}
	return true;
}

static int32 Hands(UPurrMatch* Match)
{
	return Match->FindAll("Hand").Num();
}

// The player of the other machine that is in the match, nobody while there is none
static FPlayerID Guest(UPurrMatch* Match)
{
	for (const FPurrEntity& Hand : Match->FindAll("Hand"))
	{
		FPlayerID Player;
		if (!Match->IsMine(Hand) && Match->Read(Hand, "Owner", "player", Player)) return Player;
	}
	return FPlayerID();
}

void CheckHost(UPurrMatch* Match, const FString& Folder, const FString& RoomFile)
{
	TStrongObjectPtr<UPurrLobby> Lobby(NewObject<UPurrLobby>());
	Lobby->Follow(Match);
	FPurrSent Sent;
	Check(Match->Start(Folder), TEXT("a match opens for another Unreal"));
	Until(Match, 0.5, [] { return false; });
	Check(Sent.Events.IsEmpty(), TEXT("and isn't counted while it's played alone"));
	Match->Open(Lobby->Awaits());
	if (!Until(Match, 30, [&] { return Lobby->Result.IsSet(); }) || !Lobby->Result->bOk)
	{
		Check(false, TEXT("in a room"));
		return;
	}
	Check(Lobby->Result->Room == Match->GetRoom() && Match->GetRoom().Len() == 6 && Lobby->Has(TEXT("connected with 1")) && Lobby->Has(TEXT("room ") + Match->GetRoom()),
		TEXT("Open says how it went, once there's a room to join by"));
	Check(Sent.IsOnly(TEXT("PurrLay"), 1), TEXT("and is counted as it has one"));
	const int32 Before = UWordAuthenticator::Not;
	FFileHelper::SaveStringToFile(Match->GetRoom(), *RoomFile);
	Check(Until(Match, 120, [&] { return Hands(Match) == 2; }), TEXT("the one whose word is right is let in"));
	Check(UWordAuthenticator::Not == Before + 1, TEXT("after the wrong one was turned away, and the one with none never asked"));
	Until(Match, 2, [] { return false; }); // It sees its ticks confirmed first
	Check(Match->GetPlayers().Num() == 2 && Lobby->Has(FString::Printf(TEXT("joined %d"), Guest(Match).Number)), TEXT("who came is told of, and among the match's players"));
	Check(Sent.Events.Num() == 1, TEXT("and the match isn't counted again"));
	CheckPacketsBetween(Match, Match->GetGameInstance()->GetWorld(), true);
	const FString Left = FString::Printf(TEXT("left %d"), Guest(Match).Number);
	Check(!Match->KickPlayer(FPlayerID{ 1 }, TEXT("Me?")) && Hands(Match) == 2, TEXT("the player who runs the match isn't sent out of it"));
	Check(Match->KickPlayer(Guest(Match), TEXT("Take a break.")) && Until(Match, 30, [&] { return Hands(Match) == 1; }), TEXT("a player is kicked"));
	Check(Until(Match, 10, [&] { return Lobby->Has(Left); }) && Match->GetPlayers().Num() == 1, TEXT("and told of as it goes"));
	Check(Until(Match, 60, [&] { return Hands(Match) == 2; }), TEXT("and may come back"));
	Until(Match, 2, [] { return false; }); // It sees that it's in first
	const FPlayerID Out = Guest(Match);
	Check(Match->BanPlayer(Out, TEXT("Out for good.")) && Until(Match, 30, [&] { return Hands(Match) == 1; }), TEXT("a player is banned"));
	Until(Match, 60, [&] { return IFileManager::Get().FileExists(*(RoomFile + TEXT(".banned"))); }); // It has tried to come back
	Check(Hands(Match) == 1 && Match->UnbanPlayer(Out) && Until(Match, 60, [&] { return Hands(Match) == 2; }), TEXT("and stays out until the ban is taken back"));
	Until(Match, 2, [] { return false; });
	Check(Match->EndMatch() && Until(Match, 10, [&] { return Match->GetState() == EPurrSessionState::Offline; }), TEXT("the match ends for everyone"));
	Match->Stop();

	// One that isn't there lets nobody in
	TSoftClassPtr<UMatchAuthenticator>& Named = GetMutableDefault<UPurrSettings>()->Authenticator;
	Named = TSoftClassPtr<UMatchAuthenticator>(FSoftObjectPath(TEXT("/Script/PurrTest.Nobody")));
	Check(Match->Start(Folder), TEXT("a match starts without its authenticator, which the Output Log says"));
	Match->Stop();
}

// The project's site, relay and account are run.mjs's, and nobody is signed in at first
// GetRegion as a Blueprint's node calls it, by its name
static FString RegionInBlueprint(UPurrMatch* Match)
{
	struct { FString ReturnValue; } Said;
	Match->ProcessEvent(Match->FindFunctionChecked(TEXT("GetRegion")), &Said);
	return Said.ReturnValue;
}

void CheckRooms(UPurrMatch* Match, const FString& Folder, const FString& RoomFile)
{
	UPurrSettings* Settings = GetMutableDefault<UPurrSettings>();
	Settings->HostingMode = EPurrHostingMode::Consensus;
	Settings->Region = TEXT("france");
	TStrongObjectPtr<UPurrListener> Listener(NewObject<UPurrListener>());
	Match->OnDisconnected.AddDynamic(Listener.Get(), &UPurrListener::Hear);
	Check(Match->Start(Folder) && Until(Match, 10, [&] { return Hands(Match) == 1; }) && Match->IsServer(), TEXT("with Consensus the match plays alone at first"));
	Check(Match->Open() && Until(Match, 30, [&] { return !Listener->Heard.IsEmpty(); }) && Listener->Heard.Last().Value.StartsWith(TEXT("Sign in with Tools > PurrNet")),
		TEXT("signed out, the room is refused, saying to sign in"));
	Check(Match->IsServer() && Hands(Match) == 1 && Match->GetRegion().IsEmpty(), TEXT("and the match goes on"));
	Check(FPurrNetSite::Keep(TEXT("pk_") + FString::ChrN(32, 'x').Replace(TEXT("x"), TEXT("c3"))).IsEmpty() && Match->Open() && Until(Match, 30, [&] { return !Match->GetRoom().IsEmpty() && Hands(Match) == 1; }) && !Match->IsServer(),
		TEXT("signed in, the editor registers the build, and the room opens with no host in it"));
	Check(Match->GetRegion() == TEXT("france") && RegionInBlueprint(Match) == TEXT("france"), TEXT("which says its region, in C++ and in Blueprint"));
	FFileHelper::SaveStringToFile(Match->GetRoom(), *RoomFile);
	Check(Until(Match, 60, [&] { return Hands(Match) == 2; }), TEXT("another machine joins by its code"));
	CheckPacketsBetween(Match, Match->GetGameInstance()->GetWorld(), false);
	FString TooMany;
	UPurrMatch::Register(Settings->ProjectKey, FString::ChrN(64, 'a'), 65, [&](const FString& Why) { TooMany = Why; });
	Check(Until(Match, 30, [&] { return !TooMany.IsEmpty(); }) && TooMany.Contains(TEXT("takes 2 to 64 players")) && TooMany.Contains(TEXT("PurrNet Cheetah > Max Players")),
		TEXT("a build of more players than a room takes says which setting to change"));
	FPurrNetSite::Forget();
	Match->Stop();

	// With no project, and nobody signed in
	Settings->ProjectKey.Reset();
	const int32 Heard = Listener->Heard.Num();
	Check(Match->Start(Folder) && Until(Match, 10, [&] { return Hands(Match) == 1; }) && Match->Open()
		&& Until(Match, 30, [&] { return Match->GetRoom().Len() == 6 && !Match->IsServer(); }) && Listener->Heard.Num() == Heard,
		TEXT("with no project linked, the editor has a room too"));
	Match->Stop();
}

void CheckJoin(UPurrMatch* Match, const FString& Folder, const FString& RoomFile)
{
	TStrongObjectPtr<UPurrListener> Listener(NewObject<UPurrListener>());
	Match->OnDisconnected.AddDynamic(Listener.Get(), &UPurrListener::Hear);
	Check(Match->Start(Folder), TEXT("the second Unreal's match starts"));
	FString Room;
	Until(Match, 200, [&] { return FFileHelper::LoadFileToString(Room, *RoomFile, FFileHelper::EHashOptions::None, FILEREAD_Silent) && Room.Len() == 6; });
	TStrongObjectPtr<UPurrLobby> Lobby(NewObject<UPurrLobby>());
	Lobby->Follow(Match);
	auto Told = [&](const TCHAR* Word, const TCHAR* Words)
	{
		UWordAuthenticator::Word = Word;
		Listener->Heard.Reset();
		Match->Join(Room, Lobby->Awaits());
		return Until(Match, 30, [&] { return Lobby->Result.IsSet(); }) && !Lobby->Result->bOk && Lobby->Result->Reason == EPurrDisconnectReason::Denied && Lobby->Result->Message == Words
			&& Listener->Heard.ContainsByPredicate([&](const TPair<EPurrDisconnectReason, FString>& One) { return One.Key == EPurrDisconnectReason::Denied && One.Value == Words; });
	};
	Check(Told(TEXT(""), TEXT("Say a word, then join.")), TEXT("a player with nothing to send reads why"));
	Check(Told(TEXT("wrong"), TEXT("wrong isn't the word. Schönen Tag!")), TEXT("and one turned away reads what the host said"));
	UWordAuthenticator::Word = TEXT("sesame");
	Lobby->Said.Reset();
	FPurrSent Sent;
	Match->Join(Room, Lobby->Awaits());
	Check(Until(Match, 30, [&] { return Lobby->Result.IsSet(); }) && Lobby->Result->bOk && Lobby->Result->Room == Room && Match->GetPlayers().Num() == 2
		&& Lobby->Said == TArray<FString>{ TEXT("connected with 2"), TEXT("room ") + Room, TEXT("in ") + Room }, TEXT("Join says that it went well, with both players there as it connects"));
	auto In = [&] { return Match->GetState() == EPurrSessionState::Connected && !Match->IsServer() && Hands(Match) == 2; };
	Check(Until(Match, 30, In), TEXT("with the right word it's in the other's match"));
	Check(Sent.IsOnly(TEXT("PurrLay"), 2), TEXT("and counts it, with both players"));
	Check(!Match->EndMatch() && !Match->KickAll(TEXT("Mine now.")) && In(), TEXT("which isn't its own to end, or to send others out of"));
	CheckPacketsBetween(Match, Match->GetGameInstance()->GetWorld(), true);
	auto Heard = [&](EPurrDisconnectReason Reason, const TCHAR* Words)
	{
		return Until(Match, 60, [&]
		{
			return Listener->Heard.ContainsByPredicate([&](const TPair<EPurrDisconnectReason, FString>& One) { return One.Key == Reason && One.Value == Words; });
		});
	};
	Check(Heard(EPurrDisconnectReason::Kicked, TEXT("Take a break.")), TEXT("a player kicked reads why"));
	Match->Join(Room);
	Check(Until(Match, 30, In), TEXT("and joins again"));
	Check(Heard(EPurrDisconnectReason::Banned, TEXT("Out for good.")), TEXT("a player banned reads why"));
	Listener->Heard.Reset();
	Match->Join(Room);
	Check(Heard(EPurrDisconnectReason::Banned, TEXT("Out for good.")), TEXT("and again when it tries to come back"));
	FFileHelper::SaveStringToFile(TEXT("banned"), *(RoomFile + TEXT(".banned")));
	Listener->Heard.Reset();
	bool bBack = false;
	for (int32 Try = 0; !bBack && Try < 20; Try++) // Until it's let in again
	{
		Match->Join(Room);
		bBack = Until(Match, 3, In);
	}
	Check(bBack, TEXT("let in again, it's back"));
	Check(Until(Match, 30, [&] { return Listener->Heard.Num() && Listener->Heard.Last().Key == EPurrDisconnectReason::Ended; }), TEXT("and hears the match end"));
	Until(Match, 0.5, [] { return false; });
	Check(Sent.AreAll(TEXT("PurrLay"), 2, 3), TEXT("each of the three matches it was in is counted, and leaving one isn't"));
	Match->Stop();
}

void CheckServerAuth(UPurrMatch* Match, UWorld* World)
{
	TSoftClassPtr<UMatchAuthenticator>& Named = GetMutableDefault<UPurrSettings>()->Authenticator;
	const FString Program = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("ServerTest/guarded")), File = Program + (PLATFORM_WINDOWS ? TEXT(".exe") : TEXT("")), Beside = Program + TEXT(".authenticator");
	ADrifter* Drifter = World->SpawnActor<ADrifter>();
	FFileHelper::SaveStringToFile(TEXT("old"), *Beside);
	Check(FPurrBuild::BuildServer(World, Program, false) && !FPaths::FileExists(Beside), TEXT("a server with no authenticator has none beside it, nor an older build's"));
	Named = UWordAuthenticator::StaticClass();
	Check(FPurrBuild::Build(World) && FPurrBuild::BuildServer(World, Program, false), TEXT("one is built for a project that names one"));
	FString Lines;
	FFileHelper::LoadFileToString(Lines, *Beside);
	Check(Lines.Contains(TEXT("-run=PurrAuthenticator\n")) && Lines.Contains(TEXT("PurrTest.uproject\n")), TEXT("with the program that checks who joins"));
	// The project's own settings name none, as the other checks have none
	FFileHelper::SaveStringToFile(Lines + TEXT("-ini:Game:[/Script/Purr.PurrSettings]:Authenticator=/Script/PurrTest.WordAuthenticator\n"), *Beside, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	void *Read = nullptr, *Write = nullptr;
	FPlatformProcess::CreatePipe(Read, Write);
	FProcHandle Server = FPlatformProcess::CreateProc(*File, TEXT("--udp-only --port 45953 --frames 100000"), false, true, true, nullptr, 0, nullptr, Write);
	TStrongObjectPtr<UPurrListener> Listener(NewObject<UPurrListener>());
	Match->OnDisconnected.AddDynamic(Listener.Get(), &UPurrListener::Hear);
	Check(Match->Start(FString()), TEXT("this machine's match starts"));
	Match->Advance(1.0f / 60.0f);
	FString Output;
	const auto Running = [&](float Seconds, TFunctionRef<bool()> Done)
	{
		return Until(Match, Seconds, [&] { Output += FPlatformProcess::ReadPipe(Read); return Done(); }); // Full, the pipe would hold up what the server says next
	};
	const double Began = FPlatformTime::Seconds();
	const auto Says = [&](const TCHAR* Word, TFunctionRef<bool()> Done)
	{
		UWordAuthenticator::Word = Word;
		Listener->Heard.Reset();
		Match->ConnectTo(TEXT("127.0.0.1/0"), 45953);
		return Running(40, Done);
	};
	const auto Heard = [&](const TCHAR* Words)
	{
		return Listener->Heard.ContainsByPredicate([&](const TPair<EPurrDisconnectReason, FString>& One) { return One.Key == EPurrDisconnectReason::Denied && One.Value == Words; });
	};
	bool bDenied = false;
	for (int32 Try = 0; !bDenied && Try < 5; Try++) // The editor's program takes a while to be there
	{
		bDenied = Says(TEXT("wrong"), [&] { return Listener->Heard.Num() && Listener->Heard.Last().Key == EPurrDisconnectReason::Denied; }) && Heard(TEXT("wrong isn't the word. Schönen Tag!"));
	}
	Check(bDenied, TEXT("a player the project's authenticator turns away reads what it says"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      answered after %.1f s"), FPlatformTime::Seconds() - Began);
	Check(Says(TEXT("sesame"), [&] { return Match->GetState() == EPurrSessionState::Connected && !Match->IsServer(); }), TEXT("and one it lets in plays on the server"));
	Check(Running(10, [&] { return Match->GetTick() > 30; }) && Match->GetState() == EPurrSessionState::Connected, TEXT("and goes on there"));
	Match->Leave();
	Check(Running(10, [&] { return Match->GetState() == EPurrSessionState::Offline; }), TEXT("it leaves"));
	Check(Match->Start(FString()) && Running(10, [&] { return Match->IsServer() && Match->GetState() == EPurrSessionState::Connected && Match->GetTick() > 5; }), TEXT("and plays alone again"));
	Match->Stop();
	FPlatformProcess::TerminateProc(Server); // Which ends the other by its input
	FPlatformProcess::Sleep(1.0f);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST_SERVER %s"), *(Output + FPlatformProcess::ReadPipe(Read)).Right(8000).Replace(TEXT("\n"), TEXT("\nPURR_TEST_SERVER ")));
	FPlatformProcess::CloseProc(Server);
	FPlatformProcess::ClosePipe(Read, Write);
	Named.Reset();
	Drifter->Destroy();
}
