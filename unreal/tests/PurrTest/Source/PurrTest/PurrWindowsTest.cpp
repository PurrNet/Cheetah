// The windows that say what a match does, on one that plays: the Profiler and the Schedule, opened from Tools

#include "Algo/AllOf.h"
#include "CheetahStatistics.h"
#include "Editor.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Docking/TabManager.h"
#include "IMessageLogListing.h"
#include "IPlacementModeModule.h"
#include "Logging/TokenizedMessage.h"
#include "MessageLogModule.h"
#include "Misc/AutomationTest.h"
#include "PurrPlayerSpawner.h"
#include "PurrTestCheck.h"
#include "PurrWidgets.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/SViewport.h"
#include "hero/Hero.h"
#include "runs/Counter.h"

struct FWindows
{
	int32 Step = 0;
	double Until = 0;
	TSharedPtr<SDockTab> Profiler, Schedule, Match;
	TSharedPtr<SWidget> Bar; // The one Play is in
};
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrWindowsSeen, FAutomationTestBase*, Test, TSharedRef<FWindows>, Its);

bool FPurrWindowsSeen::Update()
{
	const auto Says = [](const TSharedPtr<SDockTab>& Tab)
	{
		if (!Tab)
		{
			return FString();
		}
		LayOut(Tab->GetContent());
		return TextIn(Tab->GetContent());
	};
	// Waits until it's said, to a limit
	const auto Waits = [&](const FString& Text, const TCHAR* What, TConstArrayView<const TCHAR*> Words)
	{
		const bool bAll = Algo::AllOf(Words, [&Text](const TCHAR* Word) { return Text.Contains(Word); });
		if (!bAll && FPlatformTime::Seconds() < Its->Until)
		{
			return false;
		}
		Test->TestTrue(FString::Printf(TEXT("%s: %s"), What, *Text.Left(3000)), bAll);
		Its->Until = FPlatformTime::Seconds() + 30;
		Its->Step++;
		return true;
	};
	const auto Comes = [&](const TSharedPtr<SDockTab>& Tab, const TCHAR* What, TConstArrayView<const TCHAR*> Words) { return Waits(Says(Tab), What, Words); };
	switch (Its->Step)
	{
	case 0:
	{
		const FToolMenuSection* Tools = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools")->FindSection("PurrNet");
		Test->TestTrue(TEXT("Tools has the Profiler, the Schedule and the Match"), Tools && Tools->FindEntry("Profiler") && Tools->FindEntry("Schedule") && Tools->FindEntry("Match"));
		TArray<TSharedPtr<FPlaceableItem>> Placed;
		IPlacementModeModule::Get().GetItemsForCategory("PurrNetCheetah", Placed);
		Test->TestTrue(TEXT("Place Actors has the Player Spawner under PurrNet Cheetah"), Placed.ContainsByPredicate([](const TSharedPtr<FPlaceableItem>& Item) { return Item->AssetData.GetAsset() == APurrPlayerSpawner::StaticClass(); }));
		Its->Bar = UToolMenus::Get()->GenerateWidget("LevelEditor.LevelEditorToolBar.PlayToolBar", FToolMenuContext());
		Its->Profiler = FGlobalTabmanager::Get()->TryInvokeTab(FName("PurrProfiler"));
		Its->Schedule = FGlobalTabmanager::Get()->TryInvokeTab(FName("PurrSchedule"));
		Its->Match = FGlobalTabmanager::Get()->TryInvokeTab(FName("PurrStatus"));
		for (const TSharedPtr<SDockTab>& Tab : { Its->Profiler, Its->Schedule, Its->Match })
		{
			const FSlateBrush* Icon = Tab ? Tab->GetTabIcon() : nullptr;
			Test->TestTrue(TEXT("with their icons"), Icon && Icon->GetResourceName().ToString().Contains(TEXT("Resources/Icons/Purr")));
		}
		Its->Until = FPlatformTime::Seconds() + 30;
		Its->Step++;
		return !Test->TestTrue(TEXT("the windows open"), Its->Profiler && Its->Schedule && Its->Match);
	}
	case 1:
		if (Comes(Its->Match, TEXT("the Match says it plays alone, who is in it, what each owns, and its numbers"),
			{ TEXT("Playing alone|"), TEXT("Players (1)|"), TEXT("Player 1 (this machine): 1 owned|Hero"), TEXT("Tick|"), TEXT("Simulated Actors|") }))
		{
			Test->TestFalse(TEXT("with no room there's no code to copy, and with none typed nothing to join"), Press(Its->Match->GetContent(), TEXT("Copy")) || Press(Its->Match->GetContent(), TEXT("Join")));
			Test->TestFalse(TEXT("and alone it has no connection's numbers"), Says(Its->Match).Contains(TEXT("Ping|")) || Says(Its->Match).Contains(TEXT("Upload|")));
			const FString Bar = TextIn(Its->Bar.ToSharedRef());
			Test->TestTrue(FString::Printf(TEXT("the toolbar says it too: %s"), *Bar), Bar.Contains(TEXT("Playing alone|")));
		}
		return false;
	case 2: // Which looks at the match a few times a second
	{
		UGameViewportClient* Screen = GEditor->PlayWorld ? GEditor->PlayWorld->GetGameViewport() : nullptr;
		Waits(Screen && Screen->GetGameViewportWidget() ? TextIn(Screen->GetGameViewportWidget().ToSharedRef()) : FString(), TEXT("Cheetah Statistics has the numbers on the screen"),
			{ TEXT("Ping: host\nUpload: 0.00KB/s\nDownload: 0.00KB/s\nResimulated: 0 ticks/s\nDesyncs: 0|") });
		return false;
	}
	case 3:
		Comes(Its->Profiler, TEXT("the Profiler has a tick's time, and its systems by their C++ names"),
			{ TEXT(" ticks a second, "), TEXT("Rollbacks: none|"), TEXT("In Unreal's frame: the match "), TEXT("AHero::Move|"), TEXT("ACounter::Run|") });
		return false;
	case 4:
		Comes(Its->Schedule, TEXT("the Schedule has the same names, and says a line of the match's as the C++ one it is of"),
			{ TEXT("systems each tick"), TEXT("AHero::Move|"), TEXT("Counter.cpp:") });
		return false;
	case 5:
	{
		// ACounter::Run changes an AMark, which has text; AMule only itself, by a virtual method
		const FString Schedule = Says(Its->Schedule);
		int32 Marks = 0;
		for (int32 At = Schedule.Find(TEXT("<- hint: |Counter.cpp:")); At != INDEX_NONE; At = Schedule.Find(TEXT("<- hint: |Counter.cpp:"), ESearchCase::CaseSensitive, ESearchDir::FromStart, At + 1))
		{
			Marks++;
		}
		Test->TestEqual(TEXT("a method that changes another Actor's fields is marked once, with the line that does"), Marks, 1);
		FString Hints;
		for (const TSharedRef<FTokenizedMessage>& Message : FModuleManager::GetModuleChecked<FMessageLogModule>("MessageLog").GetLogListing("PurrNetCheetah")->GetFilteredMessages())
		{
			Hints += Message->GetSeverity() == EMessageSeverity::Info ? Message->ToText().ToString() + TEXT("\n") : FString();
		}
		Test->TestTrue(FString::Printf(TEXT("the Message Log says what to write instead: %s"), *Hints), Hints.Contains(TEXT("Counter.cpp:")) && Hints.Contains(TEXT("AMark, which keeps ACounter::Run on one thread"))
			&& Hints.Contains(TEXT("send that Actor an event instead, and change it in AMark's own ON(...) method")));
		Test->TestFalse(TEXT("and nothing of a virtual method that changes its own Actor"), Hints.Contains(TEXT("AOldMule")));
		Test->TestFalse(TEXT("nothing is said by purr's name"), Says(Its->Schedule).Contains(TEXT("AHero_Move")) || Says(Its->Profiler).Contains(TEXT("AHero_Move")));
		GEditor->RequestEndPlayMap();
		Its->Step++;
		return false;
	}
	case 6:
		if (GEditor->PlayWorld)
		{
			return false;
		}
		Comes(Its->Profiler, TEXT("once Play ends, the Profiler keeps its numbers, and says whose they are"), { TEXT("Last Play|"), TEXT(" ticks a second, "), TEXT("AHero::Move|") });
		return false;
	default:
		Test->TestTrue(TEXT("and the Schedule still has the last build's"), Says(Its->Schedule).Contains(TEXT("AHero::Move|")));
		Test->TestTrue(TEXT("the Match says how to have one"), Says(Its->Match).Contains(TEXT("Press Play")));
		Its->Match->RequestCloseTab();
		Its->Profiler->RequestCloseTab();
		Its->Schedule->RequestCloseTab();
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrWindowsTest, "Purr.Windows", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrWindowsTest::RunTest(const FString&)
{
	TestAction(TEXT("IA_Lift"), EInputActionValueType::Axis1D); // Every match the project's own C++ makes reads it
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	Level->SpawnActor<AHero>();
	Level->SpawnActor<ACounter>();
	AActor* Shows = Level->SpawnActor<AActor>();
	Shows->AddInstanceComponent(NewObject<UCheetahStatisticsComponent>(Shows, TEXT("Statistics")));
	Shows->RegisterAllComponents();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrWindowsSeen(this, MakeShared<FWindows>()));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
