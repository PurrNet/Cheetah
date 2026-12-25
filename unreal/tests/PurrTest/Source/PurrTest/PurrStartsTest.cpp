// Project Settings' start flags: Play in this editor, and a second game of the project in a
// process of its own as Play's Standalone Game is, meet in one match with no code called or typed. In a Consensus room, then
// Player Hosted

#include "Editor.h"
#include "Engine/GameInstance.h"
#include "FileHelpers.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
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
	struct FMeeting
	{
		EPurrHostingMode Mode = EPurrHostingMode::Consensus;
		int32 Step = 0;
		double Until = 0;
		FProcHandle Second;
	};

	const TCHAR* const Meet = TEXT("/Game/PurrLevels/Meet");

	FProcHandle StandaloneGame(EPurrHostingMode Mode)
	{
		const TCHAR* const Section = TEXT("[/Script/Purr.PurrSettings]");
		// As run.mjs starts an Unreal: without the last three it launches its cache's and its trace's servers, which Windows' firewall asks about
		const FString Words = FString::Printf(TEXT("\"%s\" %s -game -nullrhi -NoShaderCompile -unattended -nosound -nosplash -nopause -DDC=InstalledNoZenLocalFallback -NoZenAutoLaunch -notraceserver -ini:Game:%s:HostingMode=%s,%s:StartServerFlags=%d,%s:StartClientFlags=%d -abslog=\"%s\""),
			*FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath()), Meet, Section, Mode == EPurrHostingMode::Consensus ? TEXT("Consensus") : TEXT("PlayerHosted"),
			Section, int32(EPurrStartFlags::Editor), Section, int32(EPurrStartFlags::StandaloneGame), *FPaths::ConvertRelativePathToFull(FPaths::ProjectLogDir() / TEXT("StandaloneGame.log")));
		return FPlatformProcess::CreateProc(FPlatformProcess::ExecutablePath(), *Words, false, true, true, nullptr, 0, nullptr, nullptr);
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrMet, FAutomationTestBase*, Test, TSharedRef<FMeeting>, Its);

bool FPurrMet::Update()
{
	const UWorld* World = GEditor->PlayWorld;
	const UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	const FPurrStatus Is = Match && Match->IsRunning() ? Match->ReadStatus() : FPurrStatus();
	const bool bLate = FPlatformTime::Seconds() > Its->Until;
	const bool bConsensus = Its->Mode == EPurrHostingMode::Consensus;
	const FString Now = FString::Printf(TEXT("(room '%s', %d players, open %d, server %d)"), *Is.Room, Is.Players.Num(), Is.bOpen, Is.bServer);
	if (Its->Step == 0)
	{
		const bool bOpened = Is.State == EPurrSessionState::Connected && Is.Players.Num() == 1 && (bConsensus ? Is.Room.Len() == 6 && !Is.bServer : Is.bServer && Is.bOpen);
		if (!bOpened && !bLate)
		{
			return false;
		}
		if (!Test->TestTrue(FString(bConsensus ? TEXT("Play opens the test room by itself ") : TEXT("Player Hosted, Play hosts by itself ")) + Now, bOpened))
		{
			return true;
		}
		Its->Second = StandaloneGame(Its->Mode);
		Its->Until = FPlatformTime::Seconds() + 120;
		Its->Step++;
		return false;
	}
	const bool bBoth = Is.State == EPurrSessionState::Connected && Is.Players.Num() == 2;
	if (!bBoth && !bLate)
	{
		return false;
	}
	Test->TestTrue(TEXT("and a Standalone Game is in its match, with nothing typed ") + Now, bBoth);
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
	const EPurrHostingMode Was = Settings->HostingMode;
	Settings->StartServerFlags = int32(EPurrStartFlags::Editor);
	Settings->StartClientFlags = int32(EPurrStartFlags::StandaloneGame);
	for (const EPurrHostingMode Mode : { EPurrHostingMode::Consensus, EPurrHostingMode::PlayerHosted })
	{
		TSharedRef<FMeeting> Its = MakeShared<FMeeting>();
		Its->Mode = Mode;
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Settings, Its]
		{
			Settings->HostingMode = Its->Mode;
			Its->Until = FPlatformTime::Seconds() + 90;
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
		ADD_LATENT_AUTOMATION_COMMAND(FPurrMet(this, Its));
		ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Settings, Was]
	{
		Settings->HostingMode = Was;
		Settings->StartServerFlags = Settings->StartClientFlags = 0;
		FPurrBuild::OtherSource.Reset();
		return true;
	}));
	return true;
}
