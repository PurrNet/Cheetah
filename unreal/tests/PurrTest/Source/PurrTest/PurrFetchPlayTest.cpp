// Play pressed while the plugin's own purr is still on its way: it waits for it, and builds the match with it. run.mjs starts an
// editor for this alone, whose plugin names a release that its server holds the second half of until it's told

#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "PurrToolchain.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "levels/Door.h"

using EPurrFetched = FPurrToolchain::EPhase;

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FPurrHalfFetched, FAutomationTestBase*, Test);

bool FPurrHalfFetched::Update()
{
	const FPurrToolchain& Own = FPurrToolchain::The();
	Test->TestTrue(FString::Printf(TEXT("Play is pressed while purr is on its way (phase %d, %.0f%% of it)"), int32(Own.GetPhase()), Own.GetProgress() * 100),
		Own.GetPhase() == EPurrFetched::Fetching && FPurrToolchain::FindPurr().IsEmpty());
	// The rest comes a while after this, which Play is by then waiting for
	Test->TestTrue(TEXT("the server is told to go on"), FFileHelper::SaveStringToFile(TEXT("go"), *(FPaths::GetPath(Own.GetFolder()) / TEXT("go.txt"))));
	return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrPlaysFetched, FAutomationTestBase*, Test, double, Until);

bool FPurrPlaysFetched::Update()
{
	const UWorld* World = GEditor->PlayWorld;
	const UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	if (!(Match && Match->GetTick() >= 30) && FPlatformTime::Seconds() < Until)
	{
		return false;
	}
	const FPurrToolchain& Own = FPurrToolchain::The();
	Test->TestTrue(TEXT("the match plays"), Match && Match->GetTick() >= 30);
	Test->TestTrue(FString::Printf(TEXT("built by the purr that came: %s"), *FPurrToolchain::FindPurr()), Own.GetPhase() == EPurrFetched::Ready && FPurrToolchain::FindPurr() == Own.GetCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrFetchPlayTest, "PurrFetch.Fetch", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrFetchPlayTest::RunTest(const FString&)
{
	TestAction(TEXT("IA_Lift"), EInputActionValueType::Axis1D); // Every match the project's own C++ makes reads it
	FAutomationEditorCommonUtils::CreateNewMap()->SpawnActor<AKeeper>();
	ADD_LATENT_AUTOMATION_COMMAND(FPurrHalfFetched(this));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrPlaysFetched(this, FPlatformTime::Seconds() + 180));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
