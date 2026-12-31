// What Play does, with no window: a level's simulated Actors and the project's C++ (hero, runs: the sources purr is
// tested to lower) built into a match, and that match shown by the Actors

#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "EnhancedPlayerInput.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "IMessageLogListing.h"
#include "Logging/TokenizedMessage.h"
#include "MessageLogModule.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "Framework/Docking/TabManager.h"
#include "Misc/FileHelper.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "PurrWidgets.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "PurrSettings.h"
#include "changed/Changed.h"
#include "hero/Hero.h"
#include "maps/Bag.h"
#include "runs/Counter.h"
#include "set-input/Aimer.h"
#include "waits/Fuse.h"

template <typename T>
static TArray<T*> All(UWorld* World)
{
	TArray<T*> Found;
	for (TActorIterator<T> Actor(World); Actor; ++Actor)
	{
		Found.Add(*Actor);
	}
	return Found;
}

// The level's match as a server program, joined by its address. PURR_HIDDEN, which the test runs with, binds it to
// 127.0.0.1 alone, and --frames ends it where this test doesn't
static void CheckServer(UPurrMatch* Match, UWorld* World, const FString& File)
{
	FProcHandle Server = FPlatformProcess::CreateProc(*File, TEXT("--anonymous --udp-only --port 45951 --frames 60000"), false, true, true, nullptr, 0, nullptr, nullptr);
	Check(Server.IsValid() && Match->Start(FString()), TEXT("it runs, and so does this machine's match"));
	Match->Advance(1.0f / 60.0f);
	Check(Match->ConnectTo(TEXT("127.0.0.1/0"), 45951), TEXT("it can be connected to by its address"));
	const auto Until = [Match](TFunctionRef<bool()> Done)
	{
		for (const double End = FPlatformTime::Seconds() + 30; !Done() && FPlatformTime::Seconds() < End;)
		{
			FPlatformProcess::Sleep(0.01f);
			Match->Advance(0.01f);
		}
		return Done();
	};
	// Score hears a Damage once the server has confirmed it
	const auto Scored = [World] { int32 Sum = 0; for (const AHero* Hero : All<AHero>(World)) { Sum += Hero->Scored; } return Sum; };
	Check(Until([Match] { return Match->GetState() == EPurrSessionState::Connected && !Match->IsServer(); }), TEXT("the server makes a match, and this machine is in it"));
	Until([World] { return All<AHero>(World).Num() == 2; });
	const int32 Before = Scored();
	Check(Until([&] { return Scored() > Before + 60; }) && !Match->IsServer(), TEXT("whose level's Actors show here, their events confirmed by the server"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      state %d server %d heroes %d scored %d, %d before"), int32(Match->GetState()), Match->IsServer(), All<AHero>(World).Num(), Scored(), Before);
	Match->Stop();
	FPlatformProcess::TerminateProc(Server);
	FPlatformProcess::CloseProc(Server);
}

void CheckPlay(UGameInstance* Game, UWorld* World)
{
	UPurrMatch* Match = Game->GetSubsystem<UPurrMatch>();
	auto Frames = [Match](int32 Count)
	{
		for (int32 Frame = 0; Frame < Count; Frame++)
		{
			Match->Advance(1.0f / 60.0f);
		}
	};
	ACounter* Counter = World->SpawnActor<ACounter>();
	AHero* Ann = World->SpawnActor<AHero>(FVector(100, 200, 300), FRotator(0, 90, 0));
	AHero* Bob = World->SpawnActor<AHero>(FVector(5000, 0, 0), FRotator::ZeroRotator);
	Ann->Title = TEXT("A \"quoted\" \\ {name} é");
	Ann->Speed = 1234.5f;
	Ann->Pouch.Coins = 9;
	Ann->Pouch.From = FVector(1, 2, 3);
	Ann->Trail = { FVector(7, 8, 9) };
	Ann->Rival = Bob;
	Bob->Hp = 2;
	Counter->Numbers = { 1 };
	ABag* Bag = World->SpawnActor<ABag>(FVector::ZeroVector, FRotator::ZeroRotator);
	ABag* Runs = World->SpawnActor<ABag>(FVector(5, 0, 0), FRotator::ZeroRotator); // As compiler/unreal/tests/maps plays it
	AFuse* Fuse = World->SpawnActor<AFuse>();
	AForge* Forge = World->SpawnActor<AForge>();
	AAimer* Aimer = World->SpawnActor<AAimer>();
	Aimer->JumpAction = TestAction(TEXT("IA_Jump"), EInputActionValueType::Boolean); // One left empty is a warning
	Bag->Scores = { { TEXT("dee"), 4 }, { TEXT("gone"), 1 }, { TEXT("eve \"e\""), 6 } };
	Bag->Scores.Remove(TEXT("gone"));
	Bag->Stats.Add(5, FBagStats{ .Wins = 1, .Title = TEXT("five"), .Rounds = { 7 } });
	Bag->Seen = { 8 };
	Bag->Ores = { { EOre::Gold, 0.5f } };
	Bag->Hits.Add(Bob, 3);
	// A Blueprint of AMark, with what its Details would say. ACounter::Choose spawns it, and puts AMark there after
	UBlueprint* Made = FKismetEditorUtilities::CreateBlueprint(AMark::StaticClass(), CreatePackage(TEXT("/Temp/PurrMark")), TEXT("BP_Mark"),
		BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
	AMark* Details = Made->GeneratedClass->GetDefaultObject<AMark>();
	Details->Poked = 77;
	Details->Worth = { { TEXT("gem"), 50 }, { TEXT("ore"), 2 } };
	Details->GetRootComponent()->SetRelativeScale3D_Direct(FVector(2, 2, 2));
	Counter->Thing = Made->GeneratedClass.Get();
	Check(FPurrBuild::IsWanted(World), TEXT("a level with simulated Actors is built"));
	double Began = FPlatformTime::Seconds();
	Check(FPurrBuild::Build(World), TEXT("the project's C++ and the level build into a match"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      built in %.1f s"), FPlatformTime::Seconds() - Began);
	// What is seen below comes from the match
	Ann->Title.Reset();
	Ann->Speed = 0;
	Ann->Pouch = FPouch();
	Ann->Trail.Reset();
	Ann->Rival = nullptr;
	Ann->SetActorLocation(FVector::ZeroVector);
	Bob->Hp = 50;
	Bag->Scores.Reset();
	Bag->Stats.Reset();
	Bag->Seen = { 1, 2, 3 };
	Bag->Ores.Reset();
	Bag->Hits.Reset();
	FAimInput Aim;
	Aim.Yaw = 2;
	Aim.Stance = EAimStance::Crouch;
	Aim.Lean.Right = 1;
	Check(Session::SetInput(Aim), TEXT("the player's input can be set before the match starts"));
	Check(Match->Start(FString()), TEXT("it starts"));
	Frames(2);
	Check(Bag->Scores.FindRef(TEXT("dee")) == 4 && Bag->Scores.FindRef(TEXT("eve \"e\"")) == 6 && !Bag->Scores.Contains(TEXT("gone")), TEXT("a TMap starts as the level has it"));
	Check(Bag->Stats.Contains(5) && Bag->Stats[5].Title == TEXT("five") && Bag->Stats[5].Rounds == TArray<int32>({ 7 }), TEXT("one of structs, with their text and arrays"));
	Check(Bag->Seen.Num() == 1 && Bag->Seen.Contains(8) && Bag->Ores.FindRef(EOre::Gold) == 0.5f && Bag->Hits.Num() == 1 && Bag->Hits.FindRef(Bob) == 3, TEXT("and a TSet, and maps by an enum and by an Actor"));
	Check(All<AHero>(World).Num() == 2 && All<ACounter>(World).Num() == 1, TEXT("the level's own Actors show what they started"));
	Check(Ann->Title == TEXT("A \"quoted\" \\ {name} é") && Ann->Speed == 1234.5f && Ann->Pouch.From.Equals(FVector(100, 200, 300)) && Bob->Hp == 2 && Ann->Rival == Bob,
		TEXT("their fields start as the level has them"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      hits %s ready %d trail %d"), *FString::JoinBy(Ann->Hits, TEXT(" "), [](int32 N) { return FString::FromInt(N); }), Ann->bReady, Ann->Trail.Num());
	Check(Ann->Hits.Num() >= 2 && Ann->Hits[0] == 1 && Ann->Hits[1] == 2 && Ann->bReady && Ann->Trail.Num() >= 1 && Ann->Trail[0].Equals(FVector(7, 8, 9)), TEXT("what ON(Spawned) sets is seen in Unreal"));
	Check(Ann->GetActorLocation().Equals(FVector(100, 200, 300), 0.01), TEXT("and they are where the level has them"));
	TArray<AMark*> Marks = All<AMark>(World);
	Check(Marks.Num() == 1 && Marks[0]->GetClass() == AMark::StaticClass() && Marks[0]->Poked == 15 && Counter->Mark == Marks[0],
		TEXT("a spawned Actor is one of its class, with its fields, and is pointed at"));
	Check(Counter->Thing == Made->GeneratedClass, TEXT("a TSubclassOf is the class the level says"));
	for (AActor* Late : TArray<AActor*>{ Ann, Aimer, Counter, Marks[0], Forge })
	{
		Late->DispatchBeginPlay(); // Which has each tick, and which a game mode may do after the match began
	}
	Check(Ann->IsActorTickEnabled() && Aimer->IsActorTickEnabled(), TEXT("an Actor whose C++ has a Tick ticks"));
	Check(!Counter->IsActorTickEnabled() && !Marks[0]->IsActorTickEnabled() && !Forge->IsActorTickEnabled() && !Forge->Fuel->IsComponentTickEnabled(),
		TEXT("one that has none is left alone each frame, the level's or spawned, and so is its simulated component"));
	const int32 Beats = Counter->Beats;
	Frames(10);
	Check(Counter->Beats == Beats + 10, TEXT("a base's fields follow the match, tick by tick"));
	Check(!Counter->Mark && !All<AMark>(World).Contains(Marks[0]), TEXT("one the match destroyed is gone"));
	Marks = All<AMark>(World);
	AMark* const* Blue = Marks.FindByPredicate([Made](const AMark* One) { return One->GetClass() == Made->GeneratedClass; });
	Check(Marks.Num() == 3 && Blue && (*Blue)->Poked == 77 && (*Blue)->Beats > 50, TEXT("a Blueprint that a TSubclassOf holds is spawned, with what its Details set"));
	Check(Blue && !(*Blue)->IsActorTickEnabled(), TEXT("and is left alone each frame, with no Event Tick"));
	Check(Blue && (*Blue)->Worth.Num() == 2 && (*Blue)->Worth.FindRef(TEXT("gem")) == 50, TEXT("a TMap of its Details too"));
	Check(Runs->Scores.Num() == 3 && Runs->Scores.FindRef(TEXT("ann")) == 214 && Runs->Scores.FindRef(TEXT("bumped")) == 4 && Runs->Seen.Num() == 2 && Runs->Seen.Contains(9)
		&& Runs->Hits.FindRef(Runs) == 4 && Runs->Turns.FindRef(FPlayerID()) == 3 && Runs->Teams.Num() == 2 && Runs->Teams[1].Kills.FindRef(TEXT("x")) == 2 && Runs->Teams[1].Players[1].Title == TEXT("b"),
		TEXT("what the match does to its TMaps and TSets is seen in Unreal"));
	Check(Bag->Scores.Num() == 3 && Bag->Scores.FindRef(TEXT("reached")) == 10 && Bag->Stats.Num() == 2 && Bag->Stats[5].Wins == 2 && Bag->Stats[50].Wins == 6, TEXT("and to another Actor's"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      fuse %d counted %d, flashes %d hp %d"), Fuse->Age, Fuse->Count, Fuse->Target ? Fuse->Target->Flashes : -1, Fuse->Target ? Fuse->Target->Hp : -1);
	Check(Fuse->Age > 8 && Fuse->Count == 4 && Fuse->Target && Fuse->Target->Flashes == 3 && Fuse->Target->Hp == 6, TEXT("methods that wait go on in the match's time, and one is stopped"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      forge hp %d, shown %d times from %d, saved %d of %d, flashed %d, aimed %d at %s, fuel %d of %d"), Forge->Hp, Forge->Shows, Forge->HpWas, Forge->Saves,
		Forge->Saved, Forge->Flashes, Forge->AimsShown, *Forge->AimShown.ToString(), Forge->Fuel->LeftShown, Forge->Fuel->Left);
	Check(Forge->Hp == 11 && Forge->Lost == 4 && Forge->Rises == 2 && Forge->Shows == 3 && Forge->HpWas == 7, TEXT("ON_CHANGED(Hp, Local) runs in Unreal once for each change, with what it was"));
	Check(Forge->Saves == 3 && Forge->Saved == 1 && !Forge->Flashes, TEXT("one that's Verified once it's confirmed, with what it is too, and WithOwner for a player's alone"));
	Check(Forge->AimsShown == 1 && Forge->AimShown.Equals(FVector(100, 0, 0)) && Forge->TargetShown == Forge && !Forge->bTargetWas && Forge->Fuel->LeftShown == Forge->Fuel->Left,
		TEXT("a vector's, an Actor's and a component's fields too"));
	Fuse->Counting = Fuse->CountUp(); // Says what it's for, in the Output Log
	Check(!Fuse->Counting.IsRunning() && Fuse->Count == 4, TEXT("one called by this machine's own code runs none of it"));
	const int32* Kept = Bag->Scores.Find(TEXT("dee"));
	Frames(2);
	Check(Kept && Kept == Bag->Scores.Find(TEXT("dee")) && *Kept == 4, TEXT("one whose keys stay isn't made again each frame"));
	Check(Blue && (*Blue)->GetActorLocation().Equals(FVector(1, 1, 1)) && (*Blue)->GetActorScale3D().Equals(FVector(2, 2, 2)), TEXT("where it was spawned, at its own scale"));
	Check(Counter->Thing == AMark::StaticClass() && Counter->Things.Num() == 1 && Counter->Made && Counter->Made->GetClass() == AMark::StaticClass(), TEXT("and the match may choose another class"));
	Check(Ann->IsOwner() && Ann->OwnerId != FPlayerID(), TEXT("an Actor knows its player"));

	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      facing %f"), Aimer->Facing);
	Check(Aimer->IsOwner() && Aimer->Facing == 2 * 90 + 1 && Aimer->bCrouched, TEXT("and simulated code has it, its enum and its struct too"));
	Aim.Yaw = 3;
	Aim.Target = Aimer;
	Check(Session::SetInput(Aim), TEXT("it is set again while the match runs"));
	Frames(8);
	Check(Aimer->Mark == Aimer, TEXT("with a pointer to an Actor of the match"));
	Aim.Target = World->SpawnActor<AAimer>();
	Check(!Session::SetInput(Aim), TEXT("one to an Actor the match hasn't is refused"));
	Aim.Target->Destroy();
	const FVector NoInput = FVector::ZeroVector;
	Check(!Purr::SetInput(*TBaseStructure<FVector>::Get(), &NoInput, World), TEXT("and a struct that is no input"));

	APlayerController* Player = World->SpawnActor<APlayerController>();
	Player->PlayerInput = NewObject<UEnhancedPlayerInput>(Player);
	Match->UseInputOf(Player);
	for (const FKey& Key : { EKeys::W, EKeys::SpaceBar })
	{
		Player->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Key, IE_Pressed, 1.0f, false, 0));
	}
	Player->PlayerInput->ProcessInputStack({}, 1.0f / 60.0f, false);
	const FVector Was = Ann->GetActorLocation();
	Frames(1);
	Player->PlayerInput->ProcessInputStack({}, 1.0f / 60.0f, false); // As each frame of a game does: held, and no longer just pressed
	Frames(9);
	const TArray<ABullet*> Bullets = All<ABullet>(World);
	Check(Ann->GetActorLocation().X > Was.X + 50 && Ann->Stance == EStance::Running, TEXT("a key moves the player's Actor"));
	Check(Bullets.Num() >= 1 && Bullets[0]->Shooter && Bullets[0]->Life < 45, TEXT("and fires an Actor that knows who fired it"));

	Check(Bullets.Num() >= 1 && Bullets[0]->Speed == 2000, TEXT("with what its constructor sets"));
	// Four frames a tick: the Actor the match spawned, of the project's own class, moves its share each frame
	double Least = 1e9, Most = 0;
	for (int32 Frame = 0; Frame < 40 && Bullets.Num() >= 1; Frame++)
	{
		const FVector Before = Bullets[0]->GetActorLocation();
		Match->Advance(1.0f / 240.0f);
		if (Frame >= 8) // The frame's length just changed
		{
			Least = FMath::Min(Least, FVector::Dist(Before, Bullets[0]->GetActorLocation()));
			Most = FMath::Max(Most, FVector::Dist(Before, Bullets[0]->GetActorLocation()));
		}
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      bullet steps from %f to %f, a frame's share is %f"), Least, Most, 2000 / 240.0);
	Check(Least > 0.9 * 2000 / 240 && Most < 1.1 * 2000 / 240, TEXT("and it moves smoothly between ticks"));

	// Each sends the other a Damage of 1 every tick, and Score hears what the server confirmed, here the same machine
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      seen %d scored %d greeted %d by %s"), Ann->Seen, Ann->Scored, Ann->Greeted, *GetNameSafe(Ann->HitBy));
	const int32 Seen = Ann->Seen, Scored = Ann->Scored;
	const int32 Played = Ann->Played, Sure = Ann->PlayedSure, Rings = AHero::Rings;
	Frames(10);
	Check(Seen > 10 && Ann->Seen == Seen + 10 && Ann->HitBy == Bob, TEXT("ON(Damage, Local) runs in Unreal for its Actor, once each, with what the event holds"));
	Check(Scored > 10 && Ann->Scored == Scored + 10, TEXT("and ON(Damage, Local, Verified) once it's confirmed"));
	// Hurt calls PlayHit(Amount, From, TEXT("ow")), PlayScore(Amount) and the static Rang(Amount), which the match sends
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      played %d sure %d rings %d by %s said %s"), Ann->Played, Ann->PlayedSure, AHero::Rings, *GetNameSafe(Ann->PlayedBy), *Ann->PlayedSaid);
	Check(Played > 20 && Ann->Played == Played + 20 && Ann->PlayedBy == Bob && Ann->PlayedSaid == TEXT("ow"),
		TEXT("a VIEW_CALL that simulated code calls runs in Unreal on its Actor, once each, with what it was handed and its default"));
	Check(Sure > 10 && Ann->PlayedSure == Sure + 10, TEXT("and a VIEW_CALL(Verified) once it's confirmed"));
	Check(AHero::Rings >= Rings + 10, TEXT("and a static one with no Actor"));
	Check(Ann->Greeted == Ann->OwnerId.Number && Ann->Greeted != 0, TEXT("an Actor hears who joined"));

	Ann->SendCommand<&AHero::SetTitle>(TEXT("Zoë"));
	Counter->SendCommand<&ACounter::Tell>(TArray<int32>({ 9, 8 }), EStep::Second, Bob, FVector(1, 2, 3), true, 2.5f, FString());
	FAim Where;
	Where.At = FVector(1, 2, 3);
	Where.Power = 4;
	Where.bHard = true;
	Where.Step = EStep::Last;
	Counter->SendCommand<&ACounter::Aim>(Where, 5);
	Frames(8);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      aimed %d"), Counter->Aimed);
	Check(Counter->Aimed == 540311, TEXT("a command takes a struct, each of its fields where the match has it"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      title %s told '%s'"), *Ann->Title, *Counter->Told);
	Check(Ann->Title.StartsWith(TEXT("Zoë (")), TEXT("a command sent from Unreal runs in the match, with its text"));
	Check(Counter->Told == TEXT("1 1 2.00 1 2.5 ''") && Counter->Numbers == TArray<int32>({ 9, 8 }) && Counter->By == Ann->OwnerId && Counter->Whom == Bob,
		TEXT("and one of every kind of value, WithSender told who sent it"));
	FAim Other;
	Other.Power = 2;
	Counter->SendCommand<&ACounter::AimAll>(TArray<FAim>({ Where, Other }));
	Counter->SendCommand<&ACounter::Tell>(TArray<int32>(), EStep::Second, Bob, FVector(1, 2, 3), false, 2.5f, FString());
	Frames(8);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      aimed all %d numbers %d told '%s'"), Counter->Aimed, Counter->Numbers.Num(), *Counter->Told);
	Check(Counter->Aimed == 2000 + 41 + 100 + 20, TEXT("and a TArray of structs, each laid out"));
	Check(Counter->Numbers.IsEmpty() && Counter->Told == TEXT("1 1 2.00 0 2.5 ''"), TEXT("and an empty TArray"));
	Match->Stop();
	Forge->Destroy(); // It points at itself by now, which no level can start with

	Bob->Hp = 1;
	Runs->Hits.Reset(); // It points at itself, which a level can't start with yet
	Aimer->Mark = nullptr; // So does this
	Began = FPlatformTime::Seconds();
	Check(FPurrBuild::Build(World), TEXT("a changed level builds again"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      built in %.1f s"), FPlatformTime::Seconds() - Began);
	const FString Program = FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("ServerTest/match-server")), File = Program + (PLATFORM_WINDOWS ? TEXT(".exe") : TEXT(""));
	Began = FPlatformTime::Seconds();
	Check(FPurrBuild::BuildServer(World, Program, false) && FPaths::FileExists(File), TEXT("and into a dedicated server"));
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      built in %.1f s"), FPlatformTime::Seconds() - Began);
	Bob->Hp = 50;
	GetMutableDefault<UPurrSettings>()->bDesyncCheck = true; // What it finds is an error, and the Output Log has to have none
	Check(Match->Start(FString()), TEXT("and starts in the same editor"));
	Frames(2);
	Check(Bob->Hp == 1, TEXT("with what changed"));
	Check(Match->GetCorrectionSmoothing() == 1, TEXT("corrections are as soft as the settings say"));
	Match->SetCorrectionSmoothing(0.5f);
	Check(Match->GetCorrectionSmoothing() == 0.5f, TEXT("until the game says otherwise"));
	Check(Match->GetLateJoiners() == EPurrLateJoiners::Checked && Match->GetLateJoinLimit() == 20, TEXT("late joiners are as the settings say"));
	Match->SetLateJoinLimit(60);
	Match->SetLateJoiners(EPurrLateJoiners::AlwaysChecked);
	Check(Match->GetLateJoiners() == EPurrLateJoiners::AlwaysChecked && Match->GetLateJoinLimit() == 60, TEXT("until the game says otherwise, too"));
	Frames(60);
	const int32 Shown = Match->GetTick();
	Check(!Match->GetSeparateThread(), TEXT("the simulation runs on the game's thread"));
	Match->SetSeparateThread(true);
	Frames(60);
	Check(Match->GetSeparateThread() && Match->GetTick() > Shown + 30, TEXT("and goes on on its own"));
	Match->SetSeparateThread(false);
	const int32 Then = Match->GetTick();
	Frames(60);
	Check(Match->GetTick() > Then + 30, TEXT("and on the game's again"));
	GetMutableDefault<UPurrSettings>()->bDesyncCheck = false;
	Match->Stop();
	CheckServer(Match, World, File);
}

// The Play button itself, in a whole editor with no window (-RenderOffScreen): `Automation RunTests Purr.Play`

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrPlayed, FAutomationTestBase*, Test, FPurrPatience, Patience);

bool FPurrPlayed::Update()
{
	UWorld* World = GEditor->PlayWorld;
	UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	if (!Patience.IsOver(Match != nullptr) && (!Match || Match->GetTick() < 30))
	{
		return false;
	}
	Test->TestTrue(TEXT("Play starts the level's match, with nothing to call"), Match && Match->GetTick() >= 30);
	if (World)
	{
		const TArray<AHero*> Heroes = All<AHero>(World);
		Test->TestTrue(TEXT("the level's Actor shows it"), Heroes.Num() == 1 && Heroes[0]->Title == TEXT("Played") && Heroes[0]->Hits.Num() >= 2);
		Test->TestTrue(TEXT("BeginPlay runs, and it hears who joined"), Heroes.Num() == 1 && Heroes[0]->bBegan && Heroes[0]->Greeted == Heroes[0]->OwnerId.Number);
		Test->TestTrue(TEXT("and is this player's"), Heroes.Num() == 1 && Heroes[0]->IsOwner());
		if (Heroes.Num() == 1)
		{
			ALocalHud::LastLabel.Reset();
			IConsoleManager::Get().ProcessUserConsoleInput(TEXT("cheetah.SetFov 30*2"), *GLog, World);
			IConsoleManager::Get().ProcessUserConsoleInput(TEXT("cheetah.SetLabel \"ready now\" true"), *GLog, World);
			Test->TestTrue(TEXT("a local command reaches the live hero immediately"), Heroes[0]->LocalFov == 60.f);
			Test->TestTrue(TEXT("a static local command needs no HUD instance"), ALocalHud::LastLabel == TEXT("ready now"));
			// As Unreal has its arguments before 5.8
			ALocalHud::LastLabel.Reset();
			IConsoleObject* SetLabel = IConsoleManager::Get().FindConsoleObject(TEXT("cheetah.SetLabel"));
			if (SetLabel && SetLabel->AsCommand()) SetLabel->AsCommand()->Execute({ TEXT("\"all"), TEXT("set"), TEXT("now\""), TEXT("true") }, World, *GLog);
			Test->TestTrue(TEXT("text between quotes is one argument where Unreal split it"), ALocalHud::LastLabel == TEXT("all set now"));
		}
	}
	return true;
}

// The match that plays, saved as a recording and run again: this build's own, so every tick comes out the same
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrRecorded, FAutomationTestBase*, Test, TSharedRef<int32>, Frame);

bool FPurrRecorded::Update()
{
	UWorld* World = GEditor->PlayWorld;
	UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	if (!Match)
	{
		Test->AddError(TEXT("no match to record"));
		return true;
	}
	if (++*Frame == 1)
	{
		FString Why;
		const FString File = FPaths::ProjectSavedDir() / TEXT("same.purrrec");
		Test->TestTrue(TEXT("the match pauses and is saved as a recording"), Match->SetPaused(true) && Match->SaveRecording(File));
		const bool bOpened = Match->Replay(File, Why) && Match->ShowTick(Match->GetTravel().Last);
		Test->TestTrue(FString::Printf(TEXT("which opens: %s"), *Why), bOpened);
	}
	if (*Frame < 10) // For the match to follow
	{
		return false;
	}
	const FPurrTravel Is = Match->GetTravel();
	Test->TestTrue(FString::Printf(TEXT("its ticks come out the same: %d of %d checked, tick %d otherwise, hash %llx"), Is.Checked, Is.Last, Is.Differs, Is.Hash), Is.Last > 20 && Is.Checked == Is.Last && !Is.Differs && !Is.Unreadable && Is.Hash);
	Match->EndReplay();
	Test->TestTrue(TEXT("and the match goes on after it"), Match->SetPaused(false));
	return true;
}

// A method of the level's Actor saved with another body, while its match goes on: in the .inl its .cpp includes, which the
// watcher follows as it does a .cpp
static bool SaveHero(const TCHAR* From, const TCHAR* To)
{
	const FString File = FPaths::GameSourceDir() / TEXT("PurrTest/hero/Hero.inl");
	FString Text;
	return FFileHelper::LoadFileToString(Text, *File) && Text.ReplaceInline(From, To) == 1 && FFileHelper::SaveStringToFile(Text, *File);
}

// The line of it that has `Part`
static int32 HeroLine(const TCHAR* Part)
{
	TArray<FString> Lines;
	FFileHelper::LoadFileToStringArray(Lines, *(FPaths::GameSourceDir() / TEXT("PurrTest/hero/Hero.inl")));
	return Lines.IndexOfByPredicate([Part](const FString& Line) { return Line.Contains(Part); }) + 1;
}

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FPurrReloaded, FAutomationTestBase*, Test, FPurrPatience, Patience, int32*, Tick);

bool FPurrReloaded::Update()
{
	UWorld* World = GEditor->PlayWorld;
	UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	const TArray<AHero*> Heroes = World ? All<AHero>(World) : TArray<AHero*>();
	if (!Match || Heroes.Num() != 1)
	{
		Test->AddError(TEXT("no match to reload"));
		return true;
	}
	if (!*Tick)
	{
		*Tick = Match->GetTick();
		Test->TestTrue(TEXT("the source is saved"), SaveHero(TEXT("Stance = Step.IsZero() ? EStance::Standing"), TEXT("Stance = Step.IsZero() ? EStance::Running")));
	}
	if (!Patience.IsOver(true) && Heroes[0]->Stance != EStance::Running)
	{
		return false;
	}
	Test->TestTrue(TEXT("a saved method runs in the match that plays"), Heroes[0]->Stance == EStance::Running);
	Test->TestTrue(TEXT("which went on, with what it had"), Match->GetTick() > *Tick && Heroes[0]->Title == TEXT("Played") && Heroes[0]->Hits.Num() >= 2);
	return true;
}

// The Time Travel window on the match that plays, its buttons pressed
struct FTraveling
{
	int32 Step = 0, Waited = 0, Last = 0;
	TSharedPtr<SDockTab> Tab;
	TWeakObjectPtr<AHero> Hero;
	TArray<uint8> Saved;
	FString Said;
};
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FPurrTraveled, FAutomationTestBase*, Test, TSharedRef<FTraveling>, Its);

bool FPurrTraveled::Update()
{
	UWorld* World = GEditor->PlayWorld;
	UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
	const TArray<AHero*> Heroes = World ? All<AHero>(World) : TArray<AHero*>();
	if (!Match || Heroes.Num() != 1)
	{
		Test->AddError(TEXT("no match to travel"));
		return true;
	}
	if (Its->Step && ++Its->Waited < 10) // Frames, for the window and the match to follow
	{
		return false;
	}
	Its->Waited = 0;
	AHero* Hero = Heroes[0];
	const TSharedPtr<SWidget> Window = Its->Tab ? Its->Tab->GetContent().ToSharedPtr() : nullptr;
	const FString Text = Window ? TextIn(Window.ToSharedRef()) : FString();
	const FPurrTravel Is = Match->GetTravel();
	const auto Changed = [Hero](UObject* Of, const TCHAR* Name)
	{
		FProperty* Property = Of->GetClass()->FindPropertyByName(Name);
		FPropertyChangedEvent Event(Property, EPropertyChangeType::ValueSet);
		Event.MemberProperty = Property;
		FCoreUObjectDelegates::OnObjectPropertyChanged.Broadcast(Of, Event);
	};
	const FString File = FPaths::ProjectSavedDir() / TEXT("test.purrrec");
	switch (Its->Step++)
	{
	case 0:
	{
		const FToolMenuSection* Tools = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools")->FindSection("PurrNet");
		Test->TestTrue(TEXT("Tools has Time Travel"), Tools && Tools->FindEntry("TimeTravel"));
		Test->TestTrue(TEXT("and Build Dedicated Server"), Tools && Tools->FindEntry("DedicatedServer"));
		Its->Tab = FGlobalTabmanager::Get()->TryInvokeTab(FName("PurrTimeTravel"));
		return !Test->TestTrue(TEXT("the window opens"), Its->Tab.IsValid());
	}
	case 1:
		Test->TestTrue(FString::Printf(TEXT("it says the match runs: %s"), *Text), Text.Contains(TEXT("Pause|")) && Text.Contains(TEXT(", keeping from ")));
		Test->TestTrue(TEXT("Pause is pressed"), Press(Window.ToSharedRef(), TEXT("Pause")));
		return false;
	case 2:
		Its->Last = Is.Last;
		Test->TestTrue(TEXT("the match stands still"), Is.State == FPurrTravel::EState::Paused && Is.Shown == Is.Last && Is.Last > 20);
		Test->TestTrue(FString::Printf(TEXT("the window says so: %s"), *Text), Text.Contains(FString::Printf(TEXT("Tick %d of %d|"), Is.Last, Is.Last)) && Text.Contains(TEXT("Resume|")));
		Test->TestTrue(TEXT("Back is pressed"), Press(Window.ToSharedRef(), TEXT("Back")));
		return false;
	case 3:
		Test->TestEqual(TEXT("the tick before shows"), Is.Shown, Its->Last - 1);
		Test->TestTrue(TEXT("Step is pressed"), Press(Window.ToSharedRef(), TEXT("Step")));
		return false;
	case 4:
		Test->TestEqual(TEXT("and the next"), Is.Shown, Its->Last);
		Hero->Title = TEXT("Changed é");
		Changed(Hero, TEXT("Title"));
		Hero->Pouch.Coins = 123;
		Changed(Hero, TEXT("Pouch"));
		Hero->Trail = { FVector(1, 2, 3), FVector(4, 5, 6) };
		Changed(Hero, TEXT("Trail"));
		if (const TArray<ABag*> Bags = All<ABag>(World); Bags.Num() == 1)
		{
			Bags[0]->Scores = { { TEXT("zed é"), 11 }, { TEXT("gone"), 1 }, { TEXT("yan"), 12 } };
			Bags[0]->Scores.Remove(TEXT("gone"));
			Changed(Bags[0], TEXT("Scores"));
			Bags[0]->Stats = { { 6, FBagStats{ .Wins = 2, .Title = TEXT("six"), .Rounds = { 1, 2 } } } };
			Changed(Bags[0], TEXT("Stats"));
			Bags[0]->Seen.Empty();
			Changed(Bags[0], TEXT("Seen"));
		}
		Hero->SetActorLocation(FVector(700, 800, 900));
		Changed(Hero->GetRootComponent(), TEXT("RelativeLocation"));
		return false;
	case 5:
		Test->TestTrue(FString::Printf(TEXT("what Details changes is the match's: text %s, a struct %d, a list %d, a place %s"), *Hero->Title, Hero->Pouch.Coins, Hero->Trail.Num(), *Hero->GetActorLocation().ToString()), Hero->Title == TEXT("Changed é") && Hero->Pouch.Coins == 123 && Hero->Trail.Num() == 2
			&& Hero->Trail[1].Equals(FVector(4, 5, 6)) && Hero->GetActorLocation().Equals(FVector(700, 800, 900), 0.1));
		if (const TArray<ABag*> Bags = All<ABag>(World); Test->TestEqual(TEXT("the level's bag"), Bags.Num(), 1))
		{
			const ABag* Bag = Bags[0];
			Test->TestTrue(FString::Printf(TEXT("a TMap and a TSet too: %d, %d, %d"), Bag->Scores.Num(), Bag->Stats.Num(), Bag->Seen.Num()), Bag->Scores.Num() == 2 && Bag->Scores.FindRef(TEXT("zed é")) == 11
				&& Bag->Scores.FindRef(TEXT("yan")) == 12 && Bag->Stats.Num() == 1 && Bag->Stats.FindRef(6).Title == TEXT("six") && Bag->Stats.FindRef(6).Rounds.Num() == 2 && Bag->Seen.IsEmpty());
		}
		Test->TestTrue(TEXT("and it's still paused"),Is.State == FPurrTravel::EState::Paused);
		Hero->SetActorLocationAndRotation(FVector(70, 80, 90), FRotator(0, 90, 0));
		GEditor->BroadcastOnActorMoved(Hero);
		Test->TestTrue(TEXT("a recording is saved"), Match->SaveRecording(File));
		Test->TestTrue(TEXT("Continue From Here is pressed"), Press(Window.ToSharedRef(), TEXT("Continue From Here")));
		return false;
	case 6:
	{
		FString Why;
		Test->TestTrue(FString::Printf(TEXT("and one moved in the viewport stays there: %s"), *Hero->GetActorTransform().ToString()), FMath::Abs(Hero->GetActorLocation().Z - 90) < 1 && Hero->GetActorRotation().Yaw > 80);
		Test->TestTrue(TEXT("the match goes on with it"), Is.State == FPurrTravel::EState::Live && Is.Last > Its->Last && Hero->Title == TEXT("Changed é"));
		Test->TestTrue(TEXT("the recording opens"), Match->Replay(File, Why) && Why.IsEmpty() && Match->ShowTick(Match->GetTravel().Last));
		return false;
	}
	case 7:
		Test->TestTrue(FString::Printf(TEXT("the window says it's a recording: %s"), *Text), Text.Contains(TEXT("Recording: tick ")));
		// The build before the saved method played its first ticks, with the hero standing where it runs now
		Test->TestTrue(FString::Printf(TEXT("and which tick this build has otherwise: %d of %d checked, tick %d otherwise, hash %llx"), Is.Checked, Is.Last, Is.Differs, Is.Hash),
			Is.Last > 0 && Is.Checked == Is.Last && Is.Differs > 0 && Is.Differs < Is.Last && !Is.Unreadable && Is.Hash && Text.Contains(TEXT("different result")));
		Test->TestTrue(TEXT("Back to the Match is pressed"), Press(Window.ToSharedRef(), TEXT("Back to the Match")));
		return false;
	case 8:
		Test->TestTrue(TEXT("and it's the match again"), Is.State == FPurrTravel::EState::Paused && Hero->Title == TEXT("Changed é"));
		Test->TestTrue(TEXT("Resume is pressed"), Press(Window.ToSharedRef(), TEXT("Resume")));
		return false;
	case 9:
		Test->TestTrue(TEXT("which goes on"), Is.State == FPurrTravel::EState::Live);
		Its->Tab->RequestCloseTab();
		Its->Hero = Hero;
		Test->TestTrue(FString::Printf(TEXT("the match is saved: %s"), *Its->Said), Match->SaveCheckpoint(Its->Saved, Its->Said) && Its->Saved.Num() > 0);
		Hero->Title = TEXT("Later");
		Changed(Hero, TEXT("Title"));
		return false;
	case 10:
	{
		Test->TestTrue(TEXT("and goes on"), Hero->Title == TEXT("Later"));
		const bool bEmpty = Match->LoadCheckpoint({}, Its->Said);
		Test->TestTrue(FString::Printf(TEXT("nothing isn't loaded: %s"), *Its->Said), !bEmpty && Its->Said.Contains(TEXT("the checkpoint is empty")));
		Test->TestTrue(TEXT("what was saved is"), Match->LoadCheckpoint(Its->Saved, Its->Said));
		return false;
	}
	default:
		Test->TestTrue(FString::Printf(TEXT("the match is as it was saved, shown by the level's own Actor: %s, %s"), *Hero->Title, *Its->Said), Hero->Title == TEXT("Changed é") && Hero == Its->Hero.Get());
		return true;
	}
}

// What the Message Log has of the plugin's, each link in brackets, and how many messages that is
static FString Linked(int32& Count)
{
	FString Text;
	const TArray<TSharedRef<FTokenizedMessage>>& Messages = FModuleManager::GetModuleChecked<FMessageLogModule>("MessageLog").GetLogListing("PurrNetCheetah")->GetFilteredMessages();
	Count = Messages.Num();
	for (const TSharedRef<FTokenizedMessage>& Message : Messages)
	{
		for (const TSharedRef<IMessageToken>& Token : Message->GetMessageTokens())
		{
			const bool bLink = Token->GetType() == EMessageToken::Action;
			Text += bLink || Token->GetType() == EMessageToken::Text ? (bLink ? TEXT("[") : TEXT("")) + Token->ToText().ToString() + (bLink ? TEXT("] ") : TEXT("")) : FString();
		}
		Text += TEXT("\n");
	}
	return Text;
}

// What can't be built: a line saved in the match's code, or a Blueprint's node where there's none. And how what's said of it
// starts, after the line's link or with the node's
struct FPurrMistake
{
	const TCHAR* Line;
	const TCHAR* Said;

	bool Make() const
	{
		if (Line)
		{
			return SaveHero(TEXT("Stance = Step.IsZero()"), *(FString(Line) + TEXT("Stance = Step.IsZero()")));
		}
		FDrawing Drawn(TEXT("BP_Wrong"), ASimulatedActor::StaticClass());
		Drawn.Then(Drawn.Event(TEXT("SimulatedTick")), Drawn.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer")));
		GEditor->GetEditorWorldContext().World()->SpawnActor<AActor>(Drawn.Compile());
		return true;
	}

	FString Says() const
	{
		return Line ? FString::Printf(TEXT("[Hero.inl:%d] %s"), HeroLine(Line), Said) : FString(Said);
	}

	void Mend() const
	{
		if (Line)
		{
			SaveHero(Line, TEXT(""));
		}
	}
};
static const FPurrMistake NoFunction = { TEXT("FMath::Nothing(1);"), TEXT("PUE") }; // `purr unreal` refuses it
static const FString Deep = TEXT("const int32 Deep = ") + FString::ChrN(300, TEXT('~')) + TEXT("1;");
static const FPurrMistake TooDeep = { *Deep, TEXT("this value has too many parts in one another") }; // The compiler of what that wrote does
static const FPurrMistake NoName = { nullptr, TEXT("[BP_Wrong: Set Timer by Function Name] Type the function's name") };

static FString NamedPurr; // The one this run builds with, which its environment names before any preference

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FPurrPlayEnded, FAutomationTestBase*, Test, FPurrPatience, Patience, const FPurrMistake*, Mistake);

bool FPurrPlayEnded::Update()
{
	if (!Patience.IsOver(false) && GEditor->PlayWorld)
	{
		return false;
	}
	Test->TestTrue(TEXT("a match that didn't build ends Play"), !GEditor->PlayWorld);
	int32 Count = 0;
	const FString Said = Linked(Count);
	if (Mistake)
	{
		Test->TestTrue(FString::Printf(TEXT("the Message Log has the error, with a link to its line or its node: %s"), *Said), Said.StartsWith(Mistake->Says()) && Count == 1);
		Mistake->Mend();
	}
	else
	{
		Test->TestTrue(FString::Printf(TEXT("the Message Log says so: %s"), *Said), Said.StartsWith(TEXT("The environment variable PURR names ")) && Said.Contains(TEXT("no-purr-here, which isn't there")));
		FPlatformMisc::SetEnvironmentVar(TEXT("PURR"), *NamedPurr);
	}
	return true;
}

// While it plays what can't, its errors are the Message Log's to have, and not the test's own. AddExpectedError would take
// them for Verbose before the log has them
class FPurrWrongPlays : public FAutomationTestBase
{
public:
	using FAutomationTestBase::FAutomationTestBase;
	virtual bool SuppressLogs() override { return bWrong; }
	static inline bool bWrong = false;
};

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FPurrPlayTest, FPurrWrongPlays, "Purr.Play", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrPlayTest::RunTest(const FString&)
{
	UWorld* Level = FAutomationEditorCommonUtils::CreateNewMap();
	Level->SpawnActor<AHero>()->Title = TEXT("Played");
	Level->SpawnActor<ACounter>();
	Level->SpawnActor<ABag>();
	TestAction(TEXT("IA_Lift"), EInputActionValueType::Axis1D);
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrPlayed(this, FPurrPatience{ 60 }));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrRecorded(this, MakeShared<int32>(0)));
	static int32 Tick;
	Tick = 0;
	ADD_LATENT_AUTOMATION_COMMAND(FPurrReloaded(this, FPurrPatience{ 90 }, &Tick));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrTraveled(this, MakeShared<FTraveling>()));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([] {
		bWrong = true;
		NamedPurr = FPlatformMisc::GetEnvironmentVariable(TEXT("PURR"));
		FPlatformMisc::SetEnvironmentVar(TEXT("PURR"), *FPaths::ConvertRelativePathToFull(FPaths::ProjectIntermediateDir() / TEXT("no-purr-here")));
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FPurrPlayEnded(this, FPurrPatience{ 90 }, nullptr));
	for (const FPurrMistake* Mistake : { &NoFunction, &TooDeep, &NoName })
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Mistake] { return Mistake->Make(); }));
		ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
		ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
		ADD_LATENT_AUTOMATION_COMMAND(FPurrPlayEnded(this, FPurrPatience{ 150 }, Mistake));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([] { bWrong = false; return true; }));
	return true;
}
