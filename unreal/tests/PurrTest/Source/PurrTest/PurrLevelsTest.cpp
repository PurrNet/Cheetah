// OpenLevel in simulated C++ (levels/Door.cpp): the match opens the level, Unreal follows it, and the match goes on

#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "PurrBuild.h"
#include "PurrMatch.h"
#include "PurrSettings.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "levels/Door.h"
#include "PurrTestCheck.h"
#include "streams/Streamer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace
{
	struct FLeveling
	{
		int32 Step = 0;
		double Until = 0;
		TWeakObjectPtr<UWorld> First;
		TWeakObjectPtr<UPurrMatch> Match;
		TWeakObjectPtr<ADoor> Door;
		int32 Tick = 0;
		int32 Kept = 0; // The most ticks a keeper had counted
	};

	ADoor* OnlyDoor(UWorld* World)
	{
		TArray<ADoor*> Found;
		for (TActorIterator<ADoor> It(World); It; ++It)
		{
			Found.Add(*It);
		}
		return Found.Num() == 1 ? Found[0] : nullptr;
	}

	// The keepers in a level, and the most ticks one of them has counted
	int32 Keepers(UWorld* World, int32& Most)
	{
		int32 Count = 0;
		Most = -1;
		if (!World)
		{
			return 0;
		}
		for (TActorIterator<AKeeper> It(World); It; ++It)
		{
			Count++;
			Most = FMath::Max(Most, It->Kept);
		}
		return Count;
	}

	FString LevelOf(const UWorld* World)
	{
		return World ? FPackageName::GetShortName(UWorld::RemovePIEPrefix(World->GetOutermost()->GetName())) : FString();
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrLeveled, FAutomationTestBase*, Test, TSharedRef<FLeveling>, Its);

bool FPurrLeveled::Update()
{
	UWorld* World = GEditor->PlayWorld;
	UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	ADoor* Door = World ? OnlyDoor(World) : nullptr;
	const bool bLate = FPlatformTime::Seconds() > Its->Until;
	switch (Its->Step)
	{
	case 0: // The level's door shows the match
		if (!(Match && Match->GetTick() >= 30 && Door) && !bLate)
		{
			return false;
		}
		if (!Test->TestTrue(TEXT("the level's match plays, its door in it"), Match && Match->GetTick() >= 30 && Door))
		{
			return true;
		}
		Its->First = World;
		Its->Match = Match;
		Its->Door = Door;
		Its->Tick = Match->GetTick();
		Test->TestTrue(TEXT("the level's keeper is in it"), Keepers(World, Its->Kept) == 1);
		Door->SendCommand<&ADoor::Restart>(); // OpenLevel of the level it's in
		Its->Step = 1;
		return false;
	case 1: // The same level again: another world, its door the match's new one, there from the tick the last one left at
		if (!(World && World != Its->First.Get() && Door && !Its->Door.IsValid() && Door->Began >= Its->Tick) && !bLate)
		{
			return false;
		}
		Test->TestTrue(FString::Printf(TEXT("OpenLevel of the level it's in opens it again, and its door is the new one: %s, came at %d after %d"), *LevelOf(World), Door ? Door->Began : -1, Its->Tick),
			World && World != Its->First.Get() && LevelOf(World) == TEXT("Gate") && Door && Door->Began >= Its->Tick);
		Test->TestTrue(TEXT("and the match goes on, the same one"), Match && Match == Its->Match.Get() && Match->IsRunning() && Match->GetTick() > Its->Tick);
		{
			// As in Unity, the kept one and the one the level has again
			int32 Most = 0;
			const int32 Count = Keepers(World, Most);
			Test->TestTrue(FString::Printf(TEXT("Match::Keep's Actor is kept, beside the level's new one: %d keepers, %d ticks after %d"), Count, Most, Its->Kept),
				Count == 2 && Most > Its->Kept);
			Its->Kept = Most;
		}
		Its->Tick = Match ? Match->GetTick() : 0;
		Its->Step = 2;
		return false;
	default: // At its OpensAt the door opens Entry, which has none of its Actors
		if (!(LevelOf(World) == TEXT("Entry") && Match && Match->GetTick() > 240) && !bLate)
		{
			return false;
		}
		Test->TestTrue(FString::Printf(TEXT("a simulated OpenLevel opens Entry: %s"), *LevelOf(World)), LevelOf(World) == TEXT("Entry"));
		Test->TestTrue(TEXT("and the match goes on there, without the last level's door"), Match && Match == Its->Match.Get() && Match->IsRunning() && Match->GetTick() > 240 && !Door);
		{
			int32 Most = 0;
			const int32 Count = Keepers(World, Most);
			Test->TestTrue(FString::Printf(TEXT("and with both keepers, still counting: %d, %d ticks after %d"), Count, Most, Its->Kept), Count == 2 && Most > Its->Kept);
		}
		return true;
	}
}

void SaveStreamedLevel()
{
	const FString Name = TEXT("/Game/PurrLevels/Rooms");
	// One saved by an earlier run is kept, as Unreal can't save over a level it has loaded
	if (FPackageName::DoesPackageExist(Name))
	{
		UPackage* Saved = LoadPackage(nullptr, *Name, LOAD_None);
		const UWorld* Had = Saved ? UWorld::FindWorldInPackage(Saved) : nullptr;
		const bool bHas = Had && Had->PersistentLevel && Had->PersistentLevel->Actors.ContainsByPredicate(
			[](const AActor* Actor) { return Actor && Actor->IsA<AStreamed>() && Actor->GetName() == TEXT("StreamedOne"); });
		Check(bHas, TEXT("the level the project's C++ streams is saved"));
		return;
	}
	UPackage* Package = CreatePackage(*Name);
	UWorld* Rooms = UWorld::CreateWorld(EWorldType::Inactive, false, TEXT("Rooms"), Package);
	Rooms->SetFlags(RF_Public | RF_Standalone);
	FActorSpawnParameters Named;
	Named.Name = TEXT("StreamedOne"); // The key the build and the plugin find it by
	Rooms->SpawnActor<AStreamed>(AStreamed::StaticClass(), FTransform(FVector(0, 0, 50)), Named);
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Check(UPackage::SavePackage(Package, Rooms, *FPackageName::LongPackageNameToFilename(Name, FPackageName::GetMapPackageExtension()), Args),
		TEXT("the level the project's C++ streams is saved"));
	Rooms->DestroyWorld(false);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrLevelsTest, "Purr.Levels", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrLevelsTest::RunTest(const FString&)
{
	TestAction(TEXT("IA_Lift"), EInputActionValueType::Axis1D); // Every match the project's own C++ makes reads it
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	Level->SpawnActor<ADoor>()->OpensAt = 240;
	Level->SpawnActor<AKeeper>();
	// Saved, as Unreal opens a level from disk
	if (!TestTrue(TEXT("the level is saved"), UEditorLoadingAndSavingUtils::SaveMap(Level, TEXT("/Game/PurrLevels/Gate"))))
	{
		return false;
	}
	TSharedRef<FLeveling> Its = MakeShared<FLeveling>();
	Its->Until = FPlatformTime::Seconds() + 120;
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrLeveled(this, Its));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

// LoadStreamLevel in simulated C++ (streams/Streamer.cpp): Unreal loads the level beside the one Play opened, the match's
// entity is shown by that level's own Actor, and UnloadStreamLevel lets it go
namespace
{
	struct FStreaming
	{
		int32 Step = 0;
		double Until = 0;
		int32 LoadsAt = 0, UnloadsAt = 0;
	};

	TArray<AStreamed*> StreamedIn(UWorld* World)
	{
		TArray<AStreamed*> Found;
		for (TActorIterator<AStreamed> It(World); World && It; ++It)
		{
			Found.Add(*It);
		}
		return Found;
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrStreamed, FAutomationTestBase*, Test, TSharedRef<FStreaming>, Its);

bool FPurrStreamed::Update()
{
	UWorld* World = GEditor->PlayWorld;
	UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	const int32 Tick = Match ? Match->GetTick() : 0;
	const TArray<AStreamed*> Found = World ? StreamedIn(World) : TArray<AStreamed*>();
	const bool bLate = FPlatformTime::Seconds() > Its->Until;
	if (Its->Step == 0) // Loaded, and shown by the level's own Actor
	{
		// Shown: it has the entity's Began, which the match set
		if (!(Tick > Its->LoadsAt && Found.Num() > 0 && Found[0]->Began >= Its->LoadsAt && Tick < Its->UnloadsAt) && !bLate)
		{
			return false;
		}
		const bool bOwn = Found.Num() == 1 && Found[0]->GetName() == TEXT("StreamedOne") && Found[0]->GetLevel() != World->PersistentLevel
			&& Found[0]->Began >= Its->LoadsAt;
		Test->TestTrue(FString::Printf(TEXT("a simulated LoadStreamLevel loads the level beside, and the match's Actor is its own: %d found, at %d"), Found.Num(), Tick), bOwn);
		Test->TestTrue(TEXT("and the match goes on"), Match && Match->IsRunning());
		Its->Step = 1;
		return false;
	}
	if (!(Tick > Its->UnloadsAt + 30 && Found.IsEmpty()) && !bLate)
	{
		return false;
	}
	Test->TestTrue(FString::Printf(TEXT("a simulated UnloadStreamLevel lets it go: %d left at %d"), Found.Num(), Tick), Found.IsEmpty() && Tick > Its->UnloadsAt);
	Test->TestTrue(TEXT("and the match goes on without it"), Match && Match->IsRunning());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrStreamsTest, "Purr.Streams", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrStreamsTest::RunTest(const FString&)
{
	TestAction(TEXT("IA_Lift"), EInputActionValueType::Axis1D);
	TSharedRef<FStreaming> Its = MakeShared<FStreaming>();
	Its->LoadsAt = 30;
	Its->UnloadsAt = 150;
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	AStreamer* Streamer = Level->SpawnActor<AStreamer>();
	Streamer->LoadsAt = Its->LoadsAt;
	Streamer->UnloadsAt = Its->UnloadsAt;
	if (!TestTrue(TEXT("the level is saved"), UEditorLoadingAndSavingUtils::SaveMap(Level, TEXT("/Game/PurrLevels/Yard"))))
	{
		return false;
	}
	Its->Until = FPlatformTime::Seconds() + 120;
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrStreamed(this, Its));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

// A menu, which has no match: what it asks of one waits for the level it opens, whose match Play builds then. The match
// that starts in a room begins in the level this one is in
namespace
{
	struct FMenuing
	{
		int32 Step = 0;
		double Until = 0;
		TWeakObjectPtr<UWorld> World; // The step before's
		FString First;                // The first room's code
		int32 Tick = 0;
	};

	const TCHAR* const Menu = TEXT("/Game/PurrLevels/Menu");
	const TCHAR* const Hall = TEXT("/Game/PurrLevels/Hall");

	bool InRoom(const UPurrMatch* Match)
	{
		return Match && Match->IsRunning() && !Match->IsServer() && Match->GetRoom().Len() == 6;
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrMenued, FAutomationTestBase*, Test, TSharedRef<FMenuing>, Its);

bool FPurrMenued::Update()
{
	UWorld* World = GEditor->PlayWorld;
	UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	ADoor* Door = World ? OnlyDoor(World) : nullptr;
	const bool bThere = Match && World->HasBegunPlay();
	const auto Next = [&](bool bHolds, const TCHAR* What)
	{
		const FString Said = FString::Printf(TEXT("%s (in %s, tick %d, room '%s')"), What, *LevelOf(World), Match ? Match->GetTick() : -1, Match ? *Match->GetRoom() : TEXT(""));
		Its->Step = Test->TestTrue(Said, bHolds) ? Its->Step + 1 : MAX_int32;
		Its->Until = FPlatformTime::Seconds() + 90;
		Its->World = World;
		Its->Tick = Match ? Match->GetTick() : 0;
		return bHolds;
	};
	const bool bLate = FPlatformTime::Seconds() > Its->Until;
	switch (Its->Step)
	{
	case 0:
		if (!bThere && !bLate)
		{
			return false;
		}
		if (Next(bThere && !Match->IsRunning() && LevelOf(World) == TEXT("Menu"), TEXT("a level with no simulated Actors has no match")))
		{
			Test->TestTrue(TEXT("Open waits for one"), Match->Open() && !Match->IsRunning());
			Test->TestTrue(TEXT("and Leave takes it back"), Match->Leave());
			UGameplayStatics::OpenLevel(World, Hall);
		}
		return false;
	case 1:
		if (!(bThere && Door && Match->GetTick() > 10) && !bLate)
		{
			return false;
		}
		if (Next(bThere && Door && Match->IsServer() && Match->GetRoom().IsEmpty(), TEXT("the level a menu opens has its match, and one taken back isn't opened")))
		{
			Door->SendCommand<&ADoor::Out>();
		}
		return false;
	case 2:
		if (!(bThere && LevelOf(World) == TEXT("Entry") && Match->GetTick() > Its->Tick + 30) && !bLate)
		{
			return false;
		}
		if (Next(bThere && LevelOf(World) == TEXT("Entry") && Match->IsServer(), TEXT("its simulated code opens the next level")))
		{
			Match->Open();
		}
		return false;
	case 3:
		if (!(InRoom(Match) && Match->GetTick() > 10) && !bLate)
		{
			return false;
		}
		if (Next(InRoom(Match) && World == Its->World.Get() && LevelOf(World) == TEXT("Entry"), TEXT("a room's match begins in the level this one was in, which Unreal keeps")))
		{
			int32 Most = 0;
			Test->TestTrue(TEXT("with none of the first level's Actors"), !Door && Keepers(World, Most) == 0);
			Its->First = Match->GetRoom();
			UGameplayStatics::OpenLevel(World, Menu);
		}
		return false;
	case 4:
		if (!(bThere && World != Its->World.Get() && LevelOf(World) == TEXT("Menu")) && !bLate)
		{
			return false;
		}
		if (Next(bThere && !Match->IsRunning(), TEXT("back in the menu, this machine has left it")))
		{
			Match->Open();
			UGameplayStatics::OpenLevel(World, Hall);
		}
		return false;
	case 5:
		if (!(InRoom(Match) && Door && Match->GetTick() > 10) && !bLate)
		{
			return false;
		}
		if (Next(InRoom(Match) && Door && LevelOf(World) == TEXT("Hall") && Match->GetRoom() != Its->First, TEXT("the room asked for in the menu opens with the level's match")))
		{
			UGameplayStatics::OpenLevel(World, Menu);
		}
		return false;
	case 6:
		if (!(bThere && World != Its->World.Get() && LevelOf(World) == TEXT("Menu")) && !bLate)
		{
			return false;
		}
		if (Next(bThere && !Match->IsRunning(), TEXT("in the menu again")))
		{
			Match->Join(Its->First);
			UGameplayStatics::OpenLevel(World, Hall);
		}
		return false;
	case 7: // The level it's in is the match's, not the one it was joined from
		if (!(InRoom(Match) && Match->GetRoom() == Its->First && LevelOf(World) == TEXT("Entry")) && !bLate)
		{
			return false;
		}
		Next(InRoom(Match) && Match->GetRoom() == Its->First && LevelOf(World) == TEXT("Entry"), TEXT("a room joined from the menu is entered in the level its match is in"));
		return true;
	default:
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrMenusTest, "Purr.Menus", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrMenusTest::RunTest(const FString&)
{
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	Level->SpawnActor<ADoor>()->OpensAt = MAX_int32;
	Level->SpawnActor<AKeeper>();
	if (!TestTrue(TEXT("the level is saved"), UEditorLoadingAndSavingUtils::SaveMap(Level, Hall))
		|| !TestTrue(TEXT("and its menu"), UEditorLoadingAndSavingUtils::SaveMap(FAutomationEditorCommonUtils::CreateNewMap(), Menu)))
	{
		return false;
	}
	// A match of these levels' classes alone: a Consensus room takes none that hides or rewinds, as others of the project's do
	const FString Alone = FPaths::ProjectIntermediateDir() / TEXT("PurrMenus");
	if (!TestTrue(TEXT("their C++ is copied"), IPlatformFile::GetPlatformPhysical().CopyDirectoryTree(*FPaths::ConvertRelativePathToFull(Alone), *FPaths::ConvertRelativePathToFull(FPaths::GameSourceDir() / TEXT("PurrTest/levels")), true)))
	{
		return false;
	}
	FPurrBuild::OtherSource = Alone;
	UPurrSettings* Settings = GetMutableDefault<UPurrSettings>();
	const EPurrHostingMode Was = Settings->HostingMode;
	Settings->HostingMode = EPurrHostingMode::Consensus;
	TSharedRef<FMenuing> Its = MakeShared<FMenuing>();
	Its->Until = FPlatformTime::Seconds() + 120;
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrMenued(this, Its));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Settings, Was]
	{
		Settings->HostingMode = Was;
		FPurrBuild::OtherSource.Reset();
		return true;
	}));
	return true;
}
