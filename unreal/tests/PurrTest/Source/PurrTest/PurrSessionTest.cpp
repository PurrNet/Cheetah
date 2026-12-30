// What this machine's own code asks of its match: to start again once it has left, to stop from a shortcut's command, to
// join before the first frame. And levels: the one it's in opened again, one Unreal can't open, and one whose Blueprints
// no other has

#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "EnhancedPlayerInput.h"
#include "FileHelpers.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "PurrAgain.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrNodes.h"
#include "PurrSettings.h"
#include "PurrStops.h"
#include "PurrTestCheck.h"
#include "IPAddress.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/SavePackage.h"

PURR_API DECLARE_LOG_CATEGORY_EXTERN(LogPurr, Log, All); // PurrModule.h's

namespace Purr
{
	PURR_API FString CodeName(const UClass& Class); // The match's name of one (PurrNames.h)
}

namespace
{
	TWeakObjectPtr<UPurrMatch> Stopping;

	// A level of the editor's, saved, with one Actor of a class: as one that's open there
	UWorld* LevelWith(const TCHAR* Name, UClass* Class)
	{
		UPackage* Package = CreatePackage(Name);
		Package->MarkAsFullyLoaded(); // The last run left its file
		UWorld* Level = UWorld::CreateWorld(EWorldType::Editor, false, *FPackageName::GetShortName(Name), Package);
		Level->SetFlags(RF_Public | RF_Standalone);
		Level->SpawnActor<AActor>(Class);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Check(UPackage::SavePackage(Package, Level, *FPackageName::LongPackageNameToFilename(Name, FPackageName::GetMapPackageExtension()), Args), TEXT("a level with a Blueprint of its own is saved"));
		return Level;
	}

	// An Actor whose simulated tick opens a level at the 5th, or streams it in
	UClass* Opener(FDrawing& Its, const TCHAR* Level, bool bStreams = false)
	{
		UEdGraphNode* Now = Its.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchTick"));
		UEdGraphNode* Is = Its.Call(UKismetMathLibrary::StaticClass(), TEXT("EqualEqual_IntInt"));
		Its.Wire(Now, TEXT("ReturnValue"), Is, TEXT("A"));
		Its.Say(Is, TEXT("B"), TEXT("5"));
		UEdGraphNode* If = Its.Add<UK2Node_IfThenElse>([](UK2Node_IfThenElse*) {});
		Its.Wire(Is, TEXT("ReturnValue"), If, TEXT("Condition"));
		Its.Then(Its.Event(TEXT("SimulatedTick")), If);
		UEdGraphNode* Opens = Its.Call(UGameplayStatics::StaticClass(), bStreams ? TEXT("LoadStreamLevel") : TEXT("OpenLevel"));
		Its.Pin(Opens, TEXT("LevelName"), EGPD_Input)->DefaultValue = Level;
		Its.Then(If, Opens);
		return Its.Compile();
	}

	int32 Count(const UPurrMatch* Match, const UClass* Class)
	{
		return Match->FindAll(TCHAR_TO_UTF8(*Purr::CodeName(*Class))).Num();
	}
}

int32 PurrStops::Opens = 0;

void PurrStops::Stop(bool bAgain)
{
	if (UPurrMatch* Match = Stopping.Get())
	{
		const FString Folder = Match->GetBuildFolder();
		Match->Stop();
		if (bAgain) Match->Start(Folder);
	}
}

// Cellar is named by a graph of the level that's built, Vault by one that only Cellar has, and Attic is streamed
void CheckNextLevels(UPurrMatch* Match, UWorld* World)
{
	FDrawing Guard(TEXT("BP_Warden"), ASimulatedActor::StaticClass()), Dweller(TEXT("BP_Dweller"), ASimulatedActor::StaticClass()), Bat(TEXT("BP_Bat"), ASimulatedActor::StaticClass());
	for (FDrawing* One : { &Guard, &Bat })
	{
		FBlueprintEditorUtils::AddMemberVariable(One->Blueprint, TEXT("Seen"), FDrawing::Type(S::PC_Int));
		One->Compile();
		UEdGraphNode* Sees = One->Set(TEXT("Seen"));
		One->Say(Sees, TEXT("Seen"), TEXT("1"));
		One->Then(One->Event(TEXT("SimulatedTick")), Sees);
		One->Compile();
	}
	UWorld* Levels[] = { LevelWith(TEXT("/Game/PurrLevels/Vault"), Guard.Blueprint->GeneratedClass), LevelWith(TEXT("/Game/PurrLevels/Attic"), Bat.Blueprint->GeneratedClass),
		LevelWith(TEXT("/Game/PurrLevels/Cellar"), Opener(Dweller, TEXT("/Game/PurrLevels/Vault"))) };
	for (const bool bStreams : { false, true })
	{
		FDrawing Steward(bStreams ? TEXT("BP_Lamplighter") : TEXT("BP_Steward"), ASimulatedActor::StaticClass());
		AActor* Placed = World->SpawnActor<AActor>(Opener(Steward, bStreams ? TEXT("/Game/PurrLevels/Attic") : TEXT("/Game/PurrLevels/Cellar"), bStreams));
		const bool bRuns = FPurrBuild::Build(World) && Match->Start(FString());
		Check(bRuns, bStreams ? TEXT("a level whose Blueprint streams another builds, with the Blueprints only that one has") : TEXT("a level whose Blueprint opens another builds, with the Blueprints only that one has"));
		const UClass* Its = bStreams ? Bat.Blueprint->GeneratedClass : Dweller.Blueprint->GeneratedClass;
		for (int32 Frame = 0; bRuns && Frame < 60 && Match->GetTick() < 5; Frame++) Match->Advance(1 / 60.0f);
		const int32 Before = bRuns ? Count(Match, Its) : -1;
		for (int32 Frame = 0; bRuns && Frame < 60 && !Count(Match, Its); Frame++) Match->Advance(1 / 60.0f);
		Check(bRuns && !Before && Count(Match, Its) == 1, bStreams ? TEXT("and the match has them once it's streamed") : TEXT("and the match has them once it's opened"));
		Match->Stop();
		Placed->Destroy();
		World->GetGameInstance()->GetWorldContext()->TravelURL.Reset(); // Nothing travels in a commandlet
	}
	for (UWorld* Level : Levels) Level->DestroyWorld(false);
}

// A packaged game asks it of the folder it was packaged with: any but Play's is the same
void CheckStartAgain(UPurrMatch* Match, UWorld* World)
{
	AAgain* Its = World->SpawnActor<AAgain>();
	const FString Elsewhere = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("PurrElsewhere"));
	Check(FPurrBuild::Build(World), TEXT("a level that can start its match again builds"));
	IFileManager::Get().DeleteDirectory(*Elsewhere, false, true);
	IPlatformFile::GetPlatformPhysical().CopyDirectoryTree(*Elsewhere, *FPaths::ConvertRelativePathToFull(FPaths::GetPath(UPurrMatch::LevelFile())), true);
	const auto Until = [Match](TFunctionRef<bool()> Done)
	{
		const double End = FPlatformTime::Seconds() + 30;
		while (!Done() && FPlatformTime::Seconds() < End)
		{
			Match->Advance(1 / 60.0f);
			FPlatformProcess::Sleep(0.002f);
		}
		return Done();
	};
	Check(Match->Start(Elsewhere) && Until([&] { return Match->GetTick() > 5; }), TEXT("a match runs from a folder of its own"));
	Match->Leave();
	Check(Until([&] { return Match->GetState() == EPurrSessionState::Offline; }), TEXT("this machine leaves it"));
	Check(Match->Start(FString()) && Until([&] { return Match->GetState() == EPurrSessionState::Connected && Match->IsServer() && Match->GetTick() > 5; }), TEXT("and Start with nothing said starts that one again"));
	Match->Stop();
	Its->Destroy();
}

void CheckShortcuts(UPurrMatch* Match, UWorld* World)
{
	AAgain* Its = World->SpawnActor<AAgain>();
	Stopping = Match;
	APlayerController* Player = World->SpawnActor<APlayerController>();
	Player->PlayerInput = NewObject<UEnhancedPlayerInput>(Player);
	const auto Type = [World](const TCHAR* Line) // Its answer is a line of the console's, and nothing that needs fixing
	{
		LogPurr.SetVerbosity(ELogVerbosity::Warning);
		IConsoleManager::Get().ProcessUserConsoleInput(Line, *GLog, World);
		LogPurr.SetVerbosity(ELogVerbosity::Log);
	};
	Check(FPurrBuild::Build(World), TEXT("a level with a command of this machine's builds"));
	const auto Press = [&](EInputEvent Event, const FKey& Key = EKeys::F7)
	{
		Player->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Key, Event, Event == IE_Pressed ? 1.0f : 0.0f, false, 0));
		Player->PlayerInput->ProcessInputStack({}, 1 / 60.0f, false);
	};
	for (const bool bAgain : { false, true })
	{
		Check(Match->Start(FString()), TEXT("its match starts"));
		Match->UseInputOf(Player);
		for (int32 Frame = 0; Frame < 20; Frame++) Match->Advance(1 / 60.0f);
		Type(bAgain ? TEXT("cheetah.bind F7 StopNow true") : TEXT("cheetah.bind F7 StopNow false"));
		Type(TEXT("cheetah.bind F8 network")); // More to go through after it
		const int32 Was = Match->GetTick();
		Press(IE_Pressed);
		Match->Advance(1 / 60.0f);
		Check(bAgain ? Match->IsRunning() && Match->GetTick() < Was : !Match->IsRunning(), bAgain ? TEXT("one that starts another match has that one") : TEXT("a key whose command stops the match stops it"));
		Press(IE_Released);
		for (int32 Frame = 0; Frame < 20; Frame++) Match->Advance(1 / 60.0f);
		Check(Match->IsRunning() == bAgain, TEXT("and the frames after it run"));
	}
	for (const TCHAR* Key : { TEXT("cheetah.unbind F7"), TEXT("cheetah.unbind F8") }) Type(Key);
	Match->Stop();
	// F9 takes one, unless it opens Unreal's console
	TArray<FKey>& Openers = GetMutableDefault<UInputSettings>()->ConsoleKeys;
	const TArray<FKey> Before = Openers;
	for (const bool bOpens : { true, false })
	{
		if (bOpens) Openers.Add(EKeys::F9);
		else Openers = Before;
		Check(Match->Start(FString()), TEXT("its match starts"));
		Match->UseInputOf(Player);
		for (int32 Frame = 0; Frame < 20; Frame++) Match->Advance(1 / 60.0f);
		Type(TEXT("cheetah.bind F9 StopNow false"));
		Press(IE_Pressed, EKeys::F9);
		Match->Advance(1 / 60.0f);
		Check(Match->IsRunning() == bOpens, bOpens ? TEXT("a key that opens Unreal's console takes no shortcut") : TEXT("and takes one when it no longer does"));
		Press(IE_Released, EKeys::F9);
		Match->Stop(); // The next one reads the keys again
	}
	Check(Match->Start(FString()), TEXT("its match starts"));
	Match->Advance(1 / 60.0f); // Its commands are there from its first frame on
	Type(TEXT("cheetah.unbind F9"));
	Match->Stop();
	Stopping.Reset();
	Player->Destroy();
	Its->Destroy();
}

void CheckLeftOut()
{
	const TArray<FString> Fields = { TEXT("level\t1\t/Engine/Maps/Entry"), TEXT("level\t2\tRooms"), TEXT("stream\t1\t/Game/PurrLevels/Rooms"), TEXT("class\tAHero\tHero") };
	Check(FPurrBuild::LeftOut(Fields, { TEXT("/Engine/Maps/Entry"), TEXT("/Game/PurrLevels/Rooms") }).IsEmpty(), TEXT("a cook with each level the match opens lacks none"));
	Check(FPurrBuild::LeftOut(Fields, { TEXT("/Engine/Maps/Entry") }) == TArray<FString>({ TEXT("/Game/PurrLevels/Rooms") }), TEXT("and one without says which, once"));
}

// Where memory runs out Linux ends purr as it builds, and Unreal has no exit code of it: the last build isn't played in its place
void CheckKilled(UWorld* World)
{
#if PLATFORM_UNIX || PLATFORM_MAC
	AAgain* Its = World->SpawnActor<AAgain>();
	const FString Purr = FPlatformMisc::GetEnvironmentVariable(TEXT("PURR")), Ends = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("purr-ends.sh"));
	FFileHelper::SaveStringToFile(FString::Printf(TEXT("#!/bin/sh\n[ \"$1\" = unity ] && kill -9 $$\nexec '%s' \"$@\"\n"), *Purr), *Ends);
	FPlatformProcess::ExecProcess(TEXT("/bin/chmod"), *FString::Printf(TEXT("+x \"%s\""), *Ends), nullptr, nullptr, nullptr);
	FPlatformMisc::SetEnvironmentVar(TEXT("PURR"), *Ends);
	{
		const FListens Log;
		const bool bBuilt = FPurrBuild::Build(World);
		Check(!bBuilt && !FPaths::FileExists(UPurrMatch::LevelFile()), TEXT("a purr that the system ends has built nothing"));
		Check(Log.Said.Contains(TEXT("The match didn't build: the system ended purr before it was done")), TEXT("and the Output Log says so, with what to do"));
	}
	FPlatformMisc::SetEnvironmentVar(TEXT("PURR"), *Purr);
	Its->Destroy();
#endif
}

namespace
{
	struct FAgain
	{
		int32 Step = 0;
		double Until = 0;
		TWeakObjectPtr<UWorld> World;
		int32 Tick = 0;
	};

	UPurrMatch* Playing()
	{
		const UWorld* World = GEditor->PlayWorld;
		return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	}

	// Plays the level with the project's C++ that Alone has, none for an empty name
	void Plays(const TSharedRef<FAgain>& Its, const TCHAR* Alone)
	{
		const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("PurrAgain"));
		IFileManager::Get().DeleteDirectory(*Folder, false, true);
		IFileManager::Get().MakeDirectory(*Folder, true);
		for (const TCHAR* End : { TEXT(".h"), TEXT(".cpp") })
		{
			if (*Alone) IFileManager::Get().Copy(*(Folder / Alone + End), *(FPaths::GameSourceDir() / TEXT("PurrTest") / Alone + End));
		}
		FPurrBuild::OtherSource = Folder;
		Its->Until = FPlatformTime::Seconds() + 120;
	}

	bool Over()
	{
		FPurrBuild::OtherSource.Reset();
		PurrStops::Opens = 0;
		return true;
	}
}

// A game with no level but its own, opened again twice: Unreal opens it each time, and the match goes on
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrRestarted, FAutomationTestBase*, Test, TSharedRef<FAgain>, Its);

bool FPurrRestarted::Update()
{
	UWorld* World = GEditor->PlayWorld;
	UPurrMatch* Match = Playing();
	AAgain* Again = nullptr;
	if (World)
	{
		for (TActorIterator<AAgain> It(World); It; ++It) Again = *It;
	}
	const bool bThere = Match && Again && Again->Turns > 10 && World != Its->World.Get() && Match->GetTick() > Its->Tick;
	if (!bThere && FPlatformTime::Seconds() < Its->Until)
	{
		return false;
	}
	if (!Test->TestTrue(FString::Printf(TEXT("the level opened again %d times is another world of Unreal's, its match the same one"), Its->Step), bThere) || Its->Step++ == 2)
	{
		return true;
	}
	Its->World = World;
	Its->Tick = Match->GetTick();
	Its->Until = FPlatformTime::Seconds() + 30;
	Again->SendCommand<&AAgain::Restart>();
	return false;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrRestartsTest, "Purr.Restarts", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrRestartsTest::RunTest(const FString&)
{
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	Level->SpawnActor<AAgain>();
	if (!TestTrue(TEXT("the level is saved"), UEditorLoadingAndSavingUtils::SaveMap(Level, TEXT("/Game/PurrLevels/Again"))))
	{
		return false;
	}
	const TSharedRef<FAgain> Its = MakeShared<FAgain>();
	Plays(Its, TEXT("PurrAgain"));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrRestarted(this, Its));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([] { return Over(); }));
	return true;
}

// The level a match goes to has no file once Play runs, as one a package was made without
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrLostTest, "Purr.Lost", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrLostTest::RunTest(const FString&)
{
	const FString Lost = TEXT("/Game/PurrLevels/Lost");
	if (!TestTrue(TEXT("the level it goes to is saved"), UEditorLoadingAndSavingUtils::SaveMap(FAutomationEditorCommonUtils::CreateNewMap(), Lost)))
	{
		return false;
	}
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	FDrawing Goes(TEXT("BP_Goes"), ASimulatedActor::StaticClass());
	Level->SpawnActor<AActor>(Opener(Goes, *Lost));
	const TSharedRef<FAgain> Its = MakeShared<FAgain>();
	Plays(Its, TEXT(""));
	AddExpectedErrorPlain(TEXT("Unreal couldn't open the level /Game/PurrLevels/Lost"), EAutomationExpectedErrorFlags::Contains, 1);
	AddExpectedErrorPlain(TEXT("Lost"), EAutomationExpectedErrorFlags::Contains, -1);
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Its, Lost]
	{
		const UPurrMatch* Match = Playing();
		if (Its->Step == 0 && Match && Match->GetTick() > 0)
		{
			if (UPackage* Package = FindPackage(nullptr, *Lost)) // The build read it, and this editor would play the one it has
			{
				ResetLoaders(Package);
				Package->Rename(TEXT("/Temp/PurrLostOne"), nullptr, REN_DontCreateRedirectors | REN_NonTransactional);
			}
			const FString File = FPackageName::LongPackageNameToFilename(Lost, FPackageName::GetMapPackageExtension());
			TestTrue(TEXT("the level's file is gone"), IFileManager::Get().Delete(*File, false, true) && !FPaths::FileExists(File));
			Its->Step = 1;
		}
		if (Its->Step == 1 && Match && Match->GetTick() > 5)
		{
			Its->Until = FMath::Min(Its->Until, FPlatformTime::Seconds() + 5); // For Unreal to have tried
			Its->Step = 2;
		}
		return FPlatformTime::Seconds() > Its->Until;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([] { return Over(); }));
	return true;
}

// What the game's own code asks before the first frame is what it does, and not what the start flags had for it. In a game
// that opens another level, whose match starts with its first request or frame
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrAsksTest, "Purr.Asks", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrAsksTest::RunTest(const FString&)
{
	const FString Next = TEXT("/Game/PurrLevels/Asked");
	if (!TestTrue(TEXT("the level it opens is saved"), UEditorLoadingAndSavingUtils::SaveMap(FAutomationEditorCommonUtils::CreateNewMap(), Next)))
	{
		return false;
	}
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	FDrawing Asks(TEXT("BP_AsksThenGoes"), ASimulatedActor::StaticClass());
	Level->SpawnActor<AActor>(Opener(Asks, *Next));
	Level->SpawnActor<AAgain>();
	Level->SpawnActor<AStopper>();
	const TSharedRef<FAgain> Its = MakeShared<FAgain>();
	Plays(Its, TEXT("PurrAgain"));
	PurrStops::Opens = 45999;
	UPurrSettings* Settings = GetMutableDefault<UPurrSettings>();
	const EPurrHostingMode Was = Settings->HostingMode;
	Settings->HostingMode = EPurrHostingMode::PlayerHosted;
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Its]
	{
		const UPurrMatch* Match = Playing();
		if (!(Match && Match->ReadStatus().bOpen) && FPlatformTime::Seconds() < Its->Until)
		{
			return false;
		}
		ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
		FSocket* Same = Sockets->CreateSocket(NAME_DGram, TEXT("the port it asked for"), FNetworkProtocolTypes::IPv4); // As the match's own
		const TSharedRef<FInternetAddr> There = Sockets->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
		There->SetLoopbackAddress(); // Where PURR_HIDDEN has it
		There->SetPort(PurrStops::Opens);
		TestTrue(TEXT("the match is open"), Match && Match->ReadStatus().bOpen);
		TestFalse(TEXT("a level that opens as it begins opens on its own port, which is taken now"), Same->Bind(*There));
		Same->Close();
		Sockets->DestroySocket(Same);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Settings, Was]
	{
		Settings->HostingMode = Was;
		return Over();
	}));
	return true;
}
