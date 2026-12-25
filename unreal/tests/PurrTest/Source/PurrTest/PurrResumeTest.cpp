// Play stopped and pressed again goes on with its match where Editor Preferences ask it to: six
// Plays of a level with a keeper, which counts the ticks it has been in the match

#include "Editor.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "PurrEditorSettings.h"
#include "PurrMatch.h"
#include "PurrResume.h"
#include "PurrTestCheck.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "levels/Door.h"

namespace
{
	struct FResuming
	{
		double Until = 0;
		int32 Kept = 0; // The keeper's, as the last Play ended
	};

	struct FPlayed
	{
		const TCHAR* What = TEXT("");
		bool bGoesOn = false;
		const TCHAR* Says = TEXT(""); // Part of it, empty for nothing
		bool bLeaves = false;         // The match goes to the next level before it ends
		const TCHAR* In = TEXT("Resumes");
	};
}

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FPurrResumed, FAutomationTestBase*, Test, TSharedRef<FResuming>, Its, FPlayed, Play);

bool FPurrResumed::Update()
{
	UWorld* World = GEditor->PlayWorld;
	UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	AKeeper* Keeper = nullptr;
	ADoor* Door = nullptr;
	for (AActor* Actor : World ? TArray<AActor*>(World->GetCurrentLevel()->Actors) : TArray<AActor*>()) // An iterator asserts there's a world
	{
		Keeper = Keeper ? Keeper : Cast<AKeeper>(Actor);
		Door = Door ? Door : Cast<ADoor>(Actor);
	}
	const FString Level = World ? FPackageName::GetShortName(UWorld::RemovePIEPrefix(World->GetOutermost()->GetName())) : FString();
	const bool bLate = FPlatformTime::Seconds() > Its->Until;
	if (Play.What[0])
	{
		if (!(Match && Match->GetTick() > 5 && Match->GetTick() < 5000 && Keeper && Keeper->Kept > 0 && Level == Play.In) && !bLate)
		{
			return false;
		}
		// Seen within a few ticks of its start, so one that went on is past where the last one was, and one that didn't is far from it
		const bool bWent = Keeper && Keeper->Kept > Its->Kept;
		Test->TestTrue(FString::Printf(TEXT("%s: %d ticks after %d, in %s, saying '%s'"), Play.What, Keeper ? Keeper->Kept : -1, Its->Kept, *Level, *FPurrResume::Said),
			Keeper && bWent == Play.bGoesOn && Level == Play.In && (Play.Says[0] ? FPurrResume::Said.Contains(Play.Says) : FPurrResume::Said.IsEmpty()));
		Play.What = TEXT("");
		if (Play.bLeaves && Door)
		{
			Door->SendCommand<&ADoor::Out>();
		}
		Its->Kept = Keeper ? Keeper->Kept : 0;
		return false;
	}
	// Long enough that the next Play can't have come as far by itself when it's looked at
	if (!(Keeper && Keeper->Kept > Its->Kept + 400 && (!Play.bLeaves || Level == TEXT("Entry"))) && !bLate)
	{
		return false;
	}
	Test->TestFalse(TEXT("the match goes on until Play ends"), bLate);
	Its->Kept = Keeper ? Keeper->Kept : 0;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrResumeTest, "Purr.Resume", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrResumeTest::RunTest(const FString&)
{
	TestAction(TEXT("IA_Lift"), EInputActionValueType::Axis1D);
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	Level->SpawnActor<ADoor>()->OpensAt = MAX_int32;
	AKeeper* Keeper = Level->SpawnActor<AKeeper>();
	if (!TestTrue(TEXT("the level is saved"), UEditorLoadingAndSavingUtils::SaveMap(Level, TEXT("/Game/PurrLevels/Resumes"))))
	{
		return false;
	}
	UPurrEditorSettings* Settings = GetMutableDefault<UPurrEditorSettings>();
	FPurrResume::Forget();
	Settings->bResumeMatch = true;
	const TSharedRef<FResuming> Its = MakeShared<FResuming>();
	const auto Plays = [this, Its](const FPlayed& Play, TFunction<void()> Before)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Its, Before]
		{
			if (GEditor->PlayWorld)
			{
				return false; // The last Play ends in a frame of its own
			}
			Before();
			Its->Until = FPlatformTime::Seconds() + 90;
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
		ADD_LATENT_AUTOMATION_COMMAND(FPurrResumed(this, Its, Play));
		ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	};
	Plays({ TEXT("the first Play has nothing to go on with"), true, TEXT("") }, [] {});
	Plays({ TEXT("the next goes on with its match"), true, TEXT("goes on from where"), true }, [] {});
	Plays({ TEXT("and the next in the level that one went to"), true, TEXT("goes on from where"), false, TEXT("Entry") }, [] {});
	Plays({ TEXT("an Actor moved in the level starts it afresh"), false, TEXT("placed in the level has changed") }, [Keeper] { Keeper->SetActorLocation(FVector(100, 0, 0)); });
	Plays({ TEXT("one that's discarded is gone"), false, TEXT("") }, [] { FPurrResume::Forget(); });
	Plays({ TEXT("with it off, Play starts afresh"), false, TEXT("") }, [Settings] { Settings->bResumeMatch = false; });
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this]
	{
		TestFalse(TEXT("and saves nothing"), FPurrResume::HasSaved());
		return true;
	}));
	return true;
}
