// The toolbar's Play Optimized: it plays the build compiled as a packaged game's is, a press
// more ends it, and Unreal's own Play after it runs the ordinary one

#include "Editor.h"
#include "Engine/GameInstance.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "PurrMatch.h"
#include "PurrOptimizedPlay.h"
#include "PurrTestCheck.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "levels/Door.h"

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FPurrRunsFrom, FAutomationTestBase*, Test, FString, Folder,TSharedRef<double>, Until);

bool FPurrRunsFrom::Update()
{
	if (*Until == 0)
	{
		*Until = FPlatformTime::Seconds() + 90;
	}
	UWorld* World = GEditor->PlayWorld;
	const UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	const bool bRuns = Match && Match->GetTick() > 5;
	if (!bRuns && FPlatformTime::Seconds() < *Until)
	{
		return false;
	}
	const FString In = Match ? FPaths::GetCleanFilename(Match->GetBuildFolder()) : FString();
	Test->TestTrue(FString::Printf(TEXT("the match runs from %s: %s"), *Folder, *In), bRuns && In == Folder);
	Test->TestEqual(TEXT("and the button knows whose Play it is"), FPurrOptimizedPlay::Plays(), Folder == TEXT("PurrOptimized"));
	*Until = 0;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrOptimizedTest, "Purr.Optimized", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrOptimizedTest::RunTest(const FString&)
{
	TestAction(TEXT("IA_Lift"), EInputActionValueType::Axis1D); // Every match the project's own C++ makes reads it
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	Level->SpawnActor<AKeeper>();
	if (!TestTrue(TEXT("the level is saved"), UEditorLoadingAndSavingUtils::SaveMap(Level, TEXT("/Game/PurrLevels/Optimized"))))
	{
		return false;
	}
	const TSharedRef<double> Until = MakeShared<double>(0.0);
	const EPlayModeType Mode = GetDefault<ULevelEditorPlaySettings>()->LastExecutedPlayModeType;
	const auto Presses = [] { FPurrOptimizedPlay::Press(); return true; };
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(Presses));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrRunsFrom(this, TEXT("PurrOptimized"), Until));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(Presses));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Until, Mode]
	{
		*Until = *Until == 0 ? FPlatformTime::Seconds() + 20 : *Until;
		if (GEditor->PlayWorld && FPlatformTime::Seconds() < *Until)
		{
			return false;
		}
		TestNull(TEXT("a press more ends it"), GEditor->PlayWorld.Get());
		TestTrue(TEXT("and what Play itself does is as it was set"), GetDefault<ULevelEditorPlaySettings>()->LastExecutedPlayModeType == Mode);
		*Until = 0;
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrRunsFrom(this, TEXT("Purr"), Until));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
