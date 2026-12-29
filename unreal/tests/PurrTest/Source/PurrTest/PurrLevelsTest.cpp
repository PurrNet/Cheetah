// OpenLevel in simulated C++ (levels/Door.cpp): the match opens the level, Unreal follows it, and the match goes on

#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "PurrBuild.h"
#include "K2Node_AsyncAction.h"
#include "PurrDrawing.h"
#include "PurrJoinTest.h"
#include "PurrMatch.h"
#include "PurrSessionNodes.h"
#include "PurrSettings.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "levels/Door.h"
#include "PurrTestCheck.h"
#include "streams/Streamer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"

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
			[](const AActor* Actor) { return Actor && Actor->IsA<AStreamed>() && Actor->GetName() == TEXT("StreamedOne") && CastChecked<AStreamed>(Actor)->Post; });
		Check(bHas, TEXT("the level the project's C++ streams is saved"));
		return;
	}
	UPackage* Package = CreatePackage(*Name);
	UWorld* Rooms = UWorld::CreateWorld(EWorldType::Inactive, false, TEXT("Rooms"), Package);
	Rooms->SetFlags(RF_Public | RF_Standalone);
	FActorSpawnParameters Named;
	Named.Name = TEXT("StreamedOne"); // The key the build and the plugin find it by
	AStreamed* One = Rooms->SpawnActor<AStreamed>(AStreamed::StaticClass(), FTransform(FVector(0, 0, 50)), Named);
	Named.Name = TEXT("StreamedPost");
	One->Post = Rooms->SpawnActor<ATargetPoint>(ATargetPoint::StaticClass(), FTransform(FVector(300, 0, 0)), Named);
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

	bool InRoom(const UPurrMatch* Match)
	{
		return Match && Match->IsRunning() && !Match->IsServer() && Match->GetRoom().Len() == 6;
	}

	// The next Play's match has the classes of that folder of the test's alone, starts none by itself and has rooms: a Consensus
	// room takes no class that hides or rewinds, as others of the project's do. PutBack: what ends that
	bool PlaysInRooms(const TCHAR* Folder, TFunction<bool()>& PutBack)
	{
		const FString Alone = FPaths::ProjectIntermediateDir() / TEXT("PurrRooms") / Folder;
		if (!IPlatformFile::GetPlatformPhysical().CopyDirectoryTree(*FPaths::ConvertRelativePathToFull(Alone), *FPaths::ConvertRelativePathToFull(FPaths::GameSourceDir() / TEXT("PurrTest") / Folder), true))
		{
			return false;
		}
		FPurrBuild::OtherSource = Alone;
		UPurrSettings* Settings = GetMutableDefault<UPurrSettings>();
		const TTuple<EPurrHostingMode, int32, int32> Was(Settings->HostingMode, Settings->StartServerFlags, Settings->StartClientFlags);
		Settings->HostingMode = EPurrHostingMode::Consensus;
		Settings->StartServerFlags = Settings->StartClientFlags = 0;
		PutBack = [Settings, Was]
		{
			Tie(Settings->HostingMode, Settings->StartServerFlags, Settings->StartClientFlags) = Was;
			FPurrBuild::OtherSource.Reset();
			return true;
		};
		return true;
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

// A room opened, a match alone and a room joined, one after the other in the level Play opened: Unreal keeps it and the one
// streamed beside it, with the Actors that are in them, which show the next match's (UPurrMatch::FollowStreams)
namespace
{
	struct FKeeping
	{
		int32 Step = 0;
		double Until = 0;
		int32 LoadsAt = 30;
		bool bStarted = false;
		FString First; // The room's code
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AStreamed> Streamed;
		TWeakObjectPtr<AActor> Post, Plain; // The streamed level's and the first one's, which nothing simulates
	};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrStreamsKept, FAutomationTestBase*, Test, TSharedRef<FKeeping>, Its);

bool FPurrStreamsKept::Update()
{
	UWorld* World = GEditor->PlayWorld;
	UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	const TArray<AStreamed*> Found = World ? StreamedIn(World) : TArray<AStreamed*>();
	const int32 Tick = Match ? Match->GetTick() : 0;
	const bool bLate = FPlatformTime::Seconds() > Its->Until;
	const bool bAll = Its->World.Get() == World && Its->Streamed.IsValid() && Its->Post.IsValid() && Its->Plain.IsValid();
	if (Its->Step && !bAll) // Looked at each frame, as what goes may come again
	{
		Test->AddError(FString::Printf(TEXT("something went after step %d, at tick %d: the level %d, the streamed Actor %d, the plain one beside it %d, the first level's %d"),
			Its->Step, Tick, Its->World.Get() == World, Its->Streamed.IsValid(), Its->Post.IsValid(), Its->Plain.IsValid()));
		return true;
	}
	// Loaded in this match, which has moved the plain one once
	const bool bShown = Match && Tick > Its->LoadsAt + 5 && Found.Num() == 1 && Found[0]->Post && FMath::IsNearlyEqual(Found[0]->Post->GetActorLocation().Z, 100.0, 0.01);
	const auto Next = [&](bool bHolds, const TCHAR* What)
	{
		const FString Said = FString::Printf(TEXT("%s (tick %d, room '%s', %d streamed, the plain one at %.0f)"), What, Tick, Match ? *Match->GetRoom() : TEXT(""), Found.Num(),
			Found.Num() && Found[0]->Post ? Found[0]->Post->GetActorLocation().Z : -1.0);
		Its->Step = Test->TestTrue(Said, bHolds) ? Its->Step + 1 : MAX_int32;
		Its->Until = FPlatformTime::Seconds() + 60;
		return bHolds;
	};
	switch (Its->Step)
	{
	case 0:
		if (!Its->bStarted && Match && Match->IsRunning() && World->HasBegunPlay())
		{
			Its->bStarted = Match->Start(FString());
		}
		if (!bShown && !bLate)
		{
			return false;
		}
		if (Next(bShown && Found[0]->GetName() == TEXT("StreamedOne"), TEXT("the level is streamed in")))
		{
			Its->World = World;
			Its->Streamed = Found[0];
			Its->Post = Found[0]->Post.Get();
			for (TActorIterator<ATargetPoint> It(World); It; ++It)
			{
				if (*It != Found[0]->Post) Its->Plain = *It;
			}
			Match->Open();
		}
		return false;
	case 1:
		if (!(bShown && InRoom(Match)) && !bLate)
		{
			return false;
		}
		if (Next(bShown && InRoom(Match), TEXT("a room opened keeps both levels")))
		{
			Its->First = Match->GetRoom();
			Match->Start(FString());
		}
		return false;
	case 2:
		if (!(bShown && Match->IsServer()) && !bLate)
		{
			return false;
		}
		if (Next(bShown && Match->IsServer() && Match->GetRoom().IsEmpty(), TEXT("and so does a match alone started from it")))
		{
			Match->Join(Its->First);
		}
		return false;
	case 3:
		if (!(bShown && InRoom(Match)) && !bLate)
		{
			return false;
		}
		Next(bShown && InRoom(Match) && Match->GetRoom() == Its->First, TEXT("and a room joined"));
		return true;
	default:
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrStreamsKeptTest, "Purr.StreamsKept", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrStreamsKeptTest::RunTest(const FString&)
{
	TSharedRef<FKeeping> Its = MakeShared<FKeeping>();
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	AStreamer* Streamer = Level->SpawnActor<AStreamer>();
	Streamer->LoadsAt = Its->LoadsAt;
	Streamer->UnloadsAt = MAX_int32;
	Level->SpawnActor<ATargetPoint>();
	if (!TestTrue(TEXT("the level is saved"), UEditorLoadingAndSavingUtils::SaveMap(Level, TEXT("/Game/PurrLevels/Court"))))
	{
		return false;
	}
	TFunction<bool()> PutBack;
	if (!TestTrue(TEXT("its C++ is copied"), PlaysInRooms(TEXT("streams"), PutBack)))
	{
		return false;
	}
	Its->Until = FPlatformTime::Seconds() + 120;
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrStreamsKept(this, Its));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(PutBack));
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
		TStrongObjectPtr<UPurrLobby> Lobby{ NewObject<UPurrLobby>() };
		TStrongObjectPtr<UPurrOpenMatch> Node;
		FString Forgotten;            // What the Open that another call took the place of was told
		FDelegateHandle Begins;
		bool bStarted = false;        // The first level's
		bool bAgain = false;          // ...and another in its place...
		bool bNew = false;            // ...which has begun
		int32 Entered = -1;           // The match that went on to the next level, by its number
	};

	const TCHAR* const Menu = TEXT("/Game/PurrLevels/Menu");
	const TCHAR* const Hall = TEXT("/Game/PurrLevels/Hall");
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
			Test->TestTrue(TEXT("Start waits for one too"), Match->Start(FString()) && !Match->IsRunning());
			Test->TestTrue(TEXT("and is taken back so"), Match->Leave());
			UGameplayStatics::OpenLevel(World, Hall);
		}
		return false;
	case 1:
		if (!Its->bStarted && bThere && Door && Match->IsRunning())
		{
			if (FPlatformTime::Seconds() < Its->Until - 88) // Two seconds of it
			{
				return false;
			}
			Test->TestTrue(TEXT("the level a menu opens is in no match while nothing starts one, and those taken back don't"),
				Match->GetState() == EPurrSessionState::Offline && Match->GetTick() == 0 && Match->GetRoom().IsEmpty());
			Its->bStarted = true;
			Test->TestTrue(TEXT("Start starts it"), Match->Start(FString()));
			return false;
		}
		Its->bNew = Its->bNew || (Its->bAgain && Match && Match->GetTick() < Its->Tick);
		if (!(bThere && Door && Match->GetTick() > 10 && (Its->bNew || !Its->bAgain)) && !bLate)
		{
			return false;
		}
		if (!Its->bAgain && !bLate)
		{
			Its->bAgain = true;
			Its->Tick = Match->GetTick();
			Test->TestTrue(TEXT("Start in a match leaves it for a new one"), Match->Start());
			return false;
		}
		if (Next(bThere && Door && Its->bNew && Match->IsServer() && Match->GetRoom().IsEmpty(), TEXT("which plays alone, and so does the one started in its place")))
		{
			Door->SendCommand<&ADoor::Out>();
		}
		return false;
	case 2:
		if (!(bThere && LevelOf(World) == TEXT("Entry") && Match->GetTick() > Its->Tick + 30) && !bLate)
		{
			return false;
		}
		if (Its->Entered < 0 && !bLate)
		{
			Its->Entered = Match->ReadStatus().Match;
			Its->World = World;
			Its->Tick = -20; // Ten of the next one's
			Test->TestTrue(TEXT("Start in the level a match went on to leaves it for a new one"), Match->Start());
			return false;
		}
		if (bThere && Match->ReadStatus().Match == Its->Entered && !bLate)
		{
			return false;
		}
		if (Next(bThere && World == Its->World.Get() && LevelOf(World) == TEXT("Entry") && Match->IsServer(), TEXT("its simulated code opens the next level, where a match started there begins, too")))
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
		if (Next(InRoom(Match) && Match->GetRoom() == Its->First && LevelOf(World) == TEXT("Entry"), TEXT("a room joined from the menu is entered in the level its match is in")))
		{
			UGameplayStatics::OpenLevel(World, Menu);
		}
		return false;
	case 8: // With the level's name, the menu stays till it's known how the call went
		if (!(bThere && World != Its->World.Get() && LevelOf(World) == TEXT("Menu")) && !bLate)
		{
			return false;
		}
		if (Next(bThere && !Match->IsRunning(), TEXT("in the menu once more")))
		{
			Its->Lobby->Follow(Match);
			Match->Join(TEXT(" "), TEXT("Hall"), Its->Lobby->Awaits());
			Test->TestTrue(TEXT("a Join with no code says so at once"), Its->Lobby->Result.IsSet() && Its->Lobby->Result->Message == TEXT("Enter the match's code."));
			Match->Join(TEXT("ABCDEF"), TEXT("Nowhere"), Its->Lobby->Awaits());
			Test->TestTrue(TEXT("and so does one of no level"), Its->Lobby->Result.IsSet() && Its->Lobby->Result->Message.Contains(TEXT("no level named Nowhere")));
			Match->Join(TEXT("ABCDEF"), TEXT("Hall"), Its->Lobby->Awaits());
			Test->TestTrue(TEXT("a Join with a level waits"), !Its->Lobby->Result.IsSet() && Match->IsRunning());
		}
		return false;
	case 9:
		if (!Its->Lobby->Result.IsSet() && !bLate)
		{
			return false;
		}
		if (Next(Its->Lobby->Result.IsSet() && !Its->Lobby->Result->bOk && !Its->Lobby->Result->Message.IsEmpty() && World == Its->World.Get() && !Match->IsRunning(),
			TEXT("a Join that fails keeps the menu, and says why")))
		{
			// As a Blueprint's Open Match node
			Its->Node.Reset(UPurrOpenMatch::OpenMatch(World, TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/PurrLevels/Hall.Hall")))));
			Its->Node->OnOpened.AddDynamic(Its->Lobby.Get(), &UPurrLobby::NodeWell);
			Its->Node->OnFailed.AddDynamic(Its->Lobby.Get(), &UPurrLobby::NodeFailed);
			Its->Node->Activate();
		}
		return false;
	case 10:
	{
		const FString* Said = Its->Lobby->Said.FindByPredicate([](const FString& One) { return One.StartsWith(TEXT("node ")); });
		if (!Said && !bLate)
		{
			return false;
		}
		Next(Said && InRoom(Match) && *Said == TEXT("node ") + Match->GetRoom() && World == Its->World.Get(), TEXT("an Open Match node goes on once others can join, with the menu still there"));
		return false;
	}
	case 11:
		if (!(InRoom(Match) && Door && LevelOf(World) == TEXT("Hall") && Match->GetTick() > 10) && !bLate)
		{
			return false;
		}
		if (Next(InRoom(Match) && Door && LevelOf(World) == TEXT("Hall") && Its->Lobby->Said.Last() == TEXT("node ") + Match->GetRoom(), TEXT("and the level takes the menu's place, in that room")))
		{
			UGameplayStatics::OpenLevel(World, Menu);
		}
		return false;
	case 12:
		if (!(bThere && World != Its->World.Get() && LevelOf(World) == TEXT("Menu")) && !bLate)
		{
			return false;
		}
		if (Next(bThere && !Match->IsRunning(), TEXT("in the menu yet again")))
		{
			// The level's own code asks for another as it begins, before the match's first frame has the menu's
			Match->Open(FPurrSessionDone::CreateLambda([Its = Its](const FPurrSessionResult& Result) { Its->Forgotten = Result.Message; }));
			Its->Begins = FWorldDelegates::OnWorldInitializedActors.AddLambda([Its = Its, Match](const FActorsInitializedParams& Ready)
			{
				FWorldDelegates::OnWorldInitializedActors.Remove(Its->Begins);
				Ready.World->OnWorldBeginPlay.AddLambda([Its, Match] { Match->Join(Its->First, Its->Lobby->Awaits()); });
			});
			UGameplayStatics::OpenLevel(World, Hall);
		}
		return false;
	case 13:
		if (!(InRoom(Match) && LevelOf(World) == TEXT("Entry")) && !bLate)
		{
			return false;
		}
		if (Next(InRoom(Match) && Match->GetRoom() == Its->First && Its->Forgotten == TEXT("Another call took its place.") && Its->Lobby->Result.IsSet() && Its->Lobby->Result->bOk,
			TEXT("a call of the level's own takes the menu's place, which is told so")))
		{
			UGameplayStatics::OpenLevel(World, Menu);
		}
		return false;
	case 14:
		if (!(bThere && World != Its->World.Get() && LevelOf(World) == TEXT("Menu")) && !bLate)
		{
			return false;
		}
		if (Next(bThere && !Match->IsRunning(), TEXT("in the menu for the last time")))
		{
			Its->Lobby->Said.Reset();
			Match->Join(Its->First, TEXT("Hall"), Its->Lobby->Awaits());
		}
		return false;
	case 15:
		if (!(InRoom(Match) && LevelOf(World) == TEXT("Entry")) && !bLate)
		{
			return false;
		}
		Next(InRoom(Match) && LevelOf(World) == TEXT("Entry") && Its->Lobby->Said == TArray<FString>{ TEXT("connected with 1"), TEXT("room ") + Its->First, TEXT("in ") + Its->First },
			TEXT("a Join with a level enters the one its match is in, straight from the menu"));
		return true;
	default:
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrMenusTest, "Purr.Menus", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrMenusTest::RunTest(const FString&)
{
	// The nodes a menu's Blueprint waits with
	FDrawing Panel(TEXT("BP_JoinPanel"), AActor::StaticClass());
	const auto Waits = [&Panel](UClass* Of, FName Name)
	{
		return Panel.Add<UK2Node_AsyncAction>([Of, Name](UK2Node_AsyncAction* Node) { Node->InitializeProxyFromFunction(Of->FindFunctionByName(Name)); });
	};
	UEdGraphNode* Opens = Waits(UPurrOpenMatch::StaticClass(), GET_FUNCTION_NAME_CHECKED(UPurrOpenMatch, OpenMatch));
	UEdGraphNode* Joins = Waits(UPurrJoinMatch::StaticClass(), GET_FUNCTION_NAME_CHECKED(UPurrJoinMatch, JoinMatch));
	UEdGraphNode* Connects = Waits(UPurrJoinMatch::StaticClass(), GET_FUNCTION_NAME_CHECKED(UPurrJoinMatch, ConnectToMatch));
	int32 Y = 0;
	Panel.Then(FKismetEditorUtilities::AddDefaultEventNode(Panel.Blueprint, Panel.Graph, TEXT("ReceiveBeginPlay"), AActor::StaticClass(), Y), Opens);
	Panel.Then(Opens, Joins, TEXT("OnFailed"));
	Panel.Wire(Opens, TEXT("Room"), Joins, TEXT("Code"));
	Panel.Then(Joins, Connects, TEXT("OnFailed"));
	Panel.Wire(Joins, TEXT("Message"), Connects, TEXT("Address"));
	TestTrue(TEXT("a Blueprint has Open Match, Join Match and Connect To Match, with a pin for each end and what it's told"), Panel.Pin(Opens, TEXT("OnOpened"), EGPD_Output) && Panel.Pin(Joins, TEXT("OnJoined"), EGPD_Output)
		&& Panel.Pin(Joins, TEXT("Reason"), EGPD_Output) && Panel.Pin(Joins, TEXT("Level"), EGPD_Input) && Panel.Pin(Connects, TEXT("Port"), EGPD_Input) && Panel.Compile());
	AddExpectedErrorPlain(TEXT("no level named Nowhere"), EAutomationExpectedErrorFlags::Contains, 1);
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	Level->SpawnActor<ADoor>()->OpensAt = MAX_int32;
	Level->SpawnActor<AKeeper>();
	if (!TestTrue(TEXT("the level is saved"), UEditorLoadingAndSavingUtils::SaveMap(Level, Hall))
		|| !TestTrue(TEXT("and its menu"), UEditorLoadingAndSavingUtils::SaveMap(FAutomationEditorCommonUtils::CreateNewMap(), Menu)))
	{
		return false;
	}
	TFunction<bool()> PutBack;
	if (!TestTrue(TEXT("their C++ is copied"), PlaysInRooms(TEXT("levels"), PutBack)))
	{
		return false;
	}
	TSharedRef<FMenuing> Its = MakeShared<FMenuing>();
	Its->Until = FPlatformTime::Seconds() + 120;
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrMenued(this, Its));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(PutBack));
	return true;
}
