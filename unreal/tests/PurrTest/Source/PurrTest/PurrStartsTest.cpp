// Project Settings' start flags, in each Hosting Mode, with no code called or typed: Play in this editor starts, opens, hosts
// or joins what they say, or nothing, and a second game of the project in a process of its own, as Play's Standalone Game is,
// comes into its match. One that hosts with no player then joins the match it hosts

#include "Editor.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "PurrBuild.h"
#include "PurrMatch.h"
#include "PurrSettings.h"
#include "PurrTestCheck.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "levels/Door.h"

namespace
{
	// One Play, and what it comes to
	struct FMeeting
	{
		const TCHAR* What = TEXT("");
		EPurrHostingMode Mode = EPurrHostingMode::Consensus;
		int32 Servers = 0, Clients = 0;
		TFunction<bool(const FPurrStatus&)> Comes; // Empty: it stays in no match
		int32 Players = 0;                         // With a Standalone Game beside it. 0 for none
		bool bJoinsOwn = false;                    // ...and once that one's in, so does this one's player
		bool bJoins = false;
		TOptional<FPurrSessionResult> Joined;      // How that went
		double Until = 0, Since = 0;
		FProcHandle Second;
		bool bAsked = false;
	};

	const TCHAR* const Meet = TEXT("/Game/PurrLevels/Meet");
	const int32 Port = 45967;

	FProcHandle StandaloneGame(const FMeeting& Its)
	{
		const TCHAR* const Section = TEXT("[/Script/Purr.PurrSettings]");
		// With the cache run.mjs gave this editor, and no trace server: Windows' firewall asks about what else it would launch
		FString Cache;
		if (FParse::Value(FCommandLine::Get(), TEXT("-DDC="), Cache))
		{
			Cache = FString::Printf(TEXT(" -DDC=%s -NoZenAutoLaunch"), *Cache);
		}
		const FString Words = FString::Printf(TEXT("\"%s\" %s -game -nullrhi -NoShaderCompile -unattended -nosound -nosplash -nopause%s -notraceserver -ini:Game:%s:HostingMode=%s,%s:StartServerFlags=%d,%s:StartClientFlags=%d,%s:ServerPort=%d -abslog=\"%s\""),
			*FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath()), Meet, *Cache, Section, *StaticEnum<EPurrHostingMode>()->GetNameStringByValue(int64(Its.Mode)),
			Section, Its.Servers, Section, Its.Clients, Section, Port, *FPaths::ConvertRelativePathToFull(FPaths::ProjectLogDir() / TEXT("StandaloneGame.log")));
		return FPlatformProcess::CreateProc(FPlatformProcess::ExecutablePath(), *Words, false, true, true, nullptr, 0, nullptr, nullptr);
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrMet, FAutomationTestBase*, Test, TSharedRef<FMeeting>, Its);

bool FPurrMet::Update()
{
	const UWorld* World = GEditor->PlayWorld;
	UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	const FPurrStatus Is = Match && Match->IsRunning() ? Match->ReadStatus() : FPurrStatus();
	const double Time = FPlatformTime::Seconds();
	const bool bLate = Time > Its->Until;
	const FString Now = FString::Printf(TEXT("%s (room '%s', %d players, open %d, server %d, tick %d) %s"), Its->What, *Is.Room, Is.Players.Num(), Is.bOpen, Is.bServer, Match ? Match->GetTick() : -1, *Is.Message);
	if (!Its->Comes)
	{
		if (!Match || !Match->IsRunning())
		{
			return Test->TestFalse(Now + TEXT(": the level's match is loaded"), bLate) ? false : true;
		}
		Its->Since = Its->Since ? Its->Since : Time;
		if (Time < Its->Since + 2)
		{
			return false;
		}
		if (!Its->bAsked)
		{
			Test->TestTrue(Now, Is.State == EPurrSessionState::Offline && Match->GetTick() == 0 && Is.Players.IsEmpty());
			Its->bAsked = Test->TestTrue(TEXT("until its own code starts it"), Match->Start(FString()));
			return !Its->bAsked;
		}
		if ((Is.State != EPurrSessionState::Connected || Match->GetTick() < 5) && !bLate)
		{
			return false;
		}
		Test->TestTrue(TEXT("which plays alone"), Is.State == EPurrSessionState::Connected && Is.bServer && !Is.bOpen && Is.Players.Num() == 1);
		Test->TestTrue(TEXT("Leave leaves it"), Match->Leave() && Match->GetState() == EPurrSessionState::Offline);
		return true;
	}
	if (!Its->bAsked)
	{
		const bool bCame = Is.State == EPurrSessionState::Connected && Its->Comes(Is);
		if (!bCame && !bLate)
		{
			return false;
		}
		Its->Until = Time + 120;
		Its->bAsked = Test->TestTrue(Now, bCame) && Its->Players;
		if (Its->bAsked)
		{
			Its->Second = StandaloneGame(*Its);
		}
		return !Its->bAsked;
	}
	const bool bBoth = Is.State == EPurrSessionState::Connected && Is.Players.Num() == Its->Players && (!Its->bJoins || Its->Joined.IsSet());
	if (!bBoth && !bLate)
	{
		return false;
	}
	if (!Its->bJoins)
	{
		Test->TestTrue(TEXT("and a Standalone Game is in its match, with nothing typed: ") + Now, bBoth);
		if (bBoth && Its->bJoinsOwn)
		{
			Its->bJoins = true;
			Its->Players++;
			Its->Until = Time + 30;
			Match->ConnectTo(TEXT("127.0.0.1"), 7777, FPurrSessionDone::CreateLambda([Its = Its](const FPurrSessionResult& Went) { Its->Joined = Went; }));
			return false;
		}
	}
	else
	{
		Test->TestTrue(TEXT("this one's player is in it too, and is told so, and it hosts on: ") + Now + (Its->Joined.IsSet() ? Its->Joined->Message : TEXT(" with no answer")),
			bBoth && Its->Joined->bOk && Is.bServer && Is.bOpen && Is.Player);
	}
	FPlatformProcess::TerminateProc(Its->Second, true);
	FPlatformProcess::CloseProc(Its->Second);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrStartFlagsTest, "Purr.StartFlags", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrStartFlagsTest::RunTest(const FString&)
{
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	Level->SpawnActor<AKeeper>();
	if (!TestTrue(TEXT("the level is saved"), UEditorLoadingAndSavingUtils::SaveMap(Level, Meet)))
	{
		return false;
	}
	// A match of these levels' classes alone: a Consensus room takes none that hides or rewinds, as others of the project's do
	const FString Alone = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("PurrStarts"));
	if (!TestTrue(TEXT("their C++ is copied"), IPlatformFile::GetPlatformPhysical().CopyDirectoryTree(*Alone, *FPaths::ConvertRelativePathToFull(FPaths::GameSourceDir() / TEXT("PurrTest/levels")), true)))
	{
		return false;
	}
	FPurrBuild::OtherSource = Alone;
	UPurrSettings* Settings = GetMutableDefault<UPurrSettings>();
	const TTuple<EPurrHostingMode, int32, int32, int32> Was(Settings->HostingMode, Settings->StartServerFlags, Settings->StartClientFlags, Settings->ServerPort);
	using EMode = EPurrHostingMode;
	const int32 Editor = int32(EPurrStartFlags::Editor), Standalone = int32(EPurrStartFlags::StandaloneGame), Both = Editor | Standalone;
	const auto Alone1 = [](const FPurrStatus& Is) { return Is.bServer && !Is.bOpen && Is.Players.Num() == 1; };
	const auto Room = [](const FPurrStatus& Is) { return !Is.bServer && Is.Room.Len() == 6 && Is.Players.Num() == 1; };
	const FMeeting All[] = {
		{ TEXT("with no flag, Play is in no match"), EMode::Consensus, 0, 0 },
		{ TEXT("nor is it where the flags name another game"), EMode::SinglePlayer, Standalone, Standalone },
		{ TEXT("Single Player, either flag starts a match of its own"), EMode::SinglePlayer, 0, Editor, Alone1 },
		{ TEXT("in a Consensus game either opens the test room"), EMode::Consensus, Editor, Standalone, Room, 2 },
		{ TEXT("Player Hosted, both host and play"), EMode::PlayerHosted, Editor, Both, [](const FPurrStatus& Is) { return Is.bServer && Is.bOpen && Is.Player && Is.Players.Num() == 1; }, 2 },
		{ TEXT("the server flag alone hosts with no player"), EMode::PlayerHosted, Editor, Standalone, [](const FPurrStatus& Is) { return Is.bServer && Is.bOpen && !Is.Player && Is.Players.IsEmpty(); }, 1, true },
		{ TEXT("Dedicated Server, the project's own server runs beside Play, which joins it"), EMode::DedicatedServer, Editor, Both, [](const FPurrStatus& Is) { return !Is.bServer && Is.Player && Is.Players.Num() == 1; }, 2 },
	};
	for (const FMeeting& One : All)
	{
		TSharedRef<FMeeting> Its = MakeShared<FMeeting>(One);
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Settings, Its]
		{
			Settings->HostingMode = Its->Mode;
			Settings->StartServerFlags = Its->Servers;
			Settings->StartClientFlags = Its->Clients;
			Settings->ServerPort = Port;
			Its->Until = FPlatformTime::Seconds() + 150;
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
		ADD_LATENT_AUTOMATION_COMMAND(FPurrMet(this, Its));
		ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Settings, Was]
	{
		Tie(Settings->HostingMode, Settings->StartServerFlags, Settings->StartClientFlags, Settings->ServerPort) = Was;
		FPurrBuild::OtherSource.Reset();
		return true;
	}));
	return true;
}
