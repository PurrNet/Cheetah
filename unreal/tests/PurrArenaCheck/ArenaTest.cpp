// Purr.Arena: the demo as a developer first meets it. Its level is opened, Play is pressed, and its keys and panel are used.
#include "Arena.h"
#include "ArenaHud.h"
#include "Camera/CameraActor.h"
#include "Crate.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Hero.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PurrBuild.h"
#include "PurrChunkViewer.h"
#include "PurrMatch.h"
#include "Target.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"

template <typename T>
static TArray<T*> All(UWorld* World)
{
	TArray<T*> Found;
	for (T* One : TActorRange<T>(World)) Found.Add(One);
	return Found;
}

struct FArenaPlay
{
	int32 Step = 0;
	double Since = 0; // When this step began
	FVector At = FVector::ZeroVector;
	FString RoomFile; // Of -ArenaRoom=, which the second player reads the code from
	bool bLeft = false; // The match Play started in
};
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FArenaPlayed, FAutomationTestBase*, Test, TSharedRef<FArenaPlay>, Its);

bool FArenaPlayed::Update()
{
	const double Now = FPlatformTime::Seconds();
	if (!Its->Since) Its->Since = Now;
	const double Took = Now - Its->Since;
	UWorld* World = GEditor->PlayWorld;
	APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	const TArray<AHero*> Heroes = World ? All<AHero>(World) : TArray<AHero*>();
	const bool bOpens = Its->Step == 5; // A Consensus room is a new match, whose hero comes with its first ticks
	if (!Player || (Heroes.IsEmpty() && !bOpens))
	{
		if (!Its->Step && Took < (World ? 120 : 5)) return false; // Play begins at the next frame, which takes as long as the build
		Test->AddError(TEXT("nobody has a hero"));
		return true;
	}
	AHero *Hero = nullptr, *Other = nullptr; // This player's, and the one's who joins
	for (AHero* One : Heroes) (One->IsOwner() ? Hero : Other) = One;
	if (!Hero && !bOpens)
	{
		Test->AddError(TEXT("this player has no hero"));
		return true;
	}
	AArenaHud* Hud = Cast<AArenaHud>(Player->GetHUD());
	if (!Test->TestNotNull(TEXT("the panel"), Hud)) return true;
	const auto Key = [Player](const FKey& Of, EInputEvent Event) { Player->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Of, Event, 1.0f, false, 0)); };
	const auto Next = [this, Now] { Its->Step++; Its->Since = Now; return false; };
	switch (Its->Step)
	{
	case 0:
		if (Took < 1) return false;
		Test->TestTrue(TEXT("the one player has the one hero"), Heroes.Num() == 1 && Hero);
		Test->TestTrue(TEXT("seen by the level's camera"), Player->GetViewTarget() && Player->GetViewTarget()->IsA<ACameraActor>());
		Test->TestTrue(TEXT("beside the crates and the targets"), All<ACrate>(World).Num() == 6 && All<ATarget>(World).Num() == 3);
		Test->TestTrue(FString::Printf(TEXT("the panel says how to play: %s"), *Hud->Status()), Hud->Status().Contains(TEXT("WASD")));
		Test->TestTrue(FString::Printf(TEXT("it stands on the floor: %s"), *Hero->GetActorLocation().ToString()), FMath::Abs(Hero->GetActorLocation().Z - 100) < 3);
		Its->At = Hero->GetActorLocation();
		Key(EKeys::W, IE_Pressed);
		return Next();
	case 1:
		if (Took < 0.5) return false;
		Key(EKeys::W, IE_Released);
		Test->TestTrue(FString::Printf(TEXT("W walks away from the camera: %s"), *Hero->GetActorLocation().ToString()), Hero->GetActorLocation().X > Its->At.X + 100);
		Key(EKeys::SpaceBar, IE_Pressed);
		return Next();
	case 2:
		if (Took > 0.7 && Took < 0.8 && !FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
		{
			FString File;
			TArray<FColor> Pixels;
			FViewport* Viewport = World->GetGameViewport() ? World->GetGameViewport()->Viewport : nullptr;
			if (FParse::Value(FCommandLine::Get(), TEXT("-ArenaPicture="), File) && Viewport && GetViewportScreenShot(Viewport, Pixels))
			{
				for (FColor& Pixel : Pixels) Pixel.A = 255;
				FImageUtils::SaveImageByExtension(*File, FImageView(Pixels.GetData(), Viewport->GetSizeXY().X, Viewport->GetSizeXY().Y));
			}
		}
		if (!Hero->Score && Took < 40) return false;
		Key(EKeys::SpaceBar, IE_Released);
		Test->TestTrue(FString::Printf(TEXT("Space shoots a target down: %d after %.1f s"), Hero->Score, Took), Hero->Score > 0);
		Test->TestTrue(TEXT("which is gone"), All<ATarget>(World).ContainsByPredicate([](const ATarget* T) { return T->bDown; }));
		return Next();
	case 3:
		if (Took < 3.5) return false;
		Test->TestTrue(TEXT("and back three seconds later"), !All<ATarget>(World).ContainsByPredicate([](const ATarget* T) { return T->bDown; }));
		Hud->Restart();
		return Next();
	case 4:
		if (Took < 0.5) return false;
		Test->TestTrue(TEXT("Restart starts over"), !Hero->Score && Hero->GetActorLocation().Equals(Its->At, 5));
		Hud->Join(TEXT(" "));
		Test->TestTrue(FString::Printf(TEXT("Join with no code says what to do: %s"), *Hud->Status()), Hud->Status().Contains(TEXT("code first")));
		Hud->Leave();
		return Next();
	case 5:
		if (!Its->bLeft)
		{
			if (!Hud->Status().StartsWith(TEXT("Not in a match")) && Took < 20) return false;
			Its->bLeft = true;
			Test->TestTrue(FString::Printf(TEXT("Leave leaves this player in no match: %s"), *Hud->Status()), Hud->Status().StartsWith(TEXT("Not in a match")));
			Hud->Open();
			return false;
		}
		if (!(Hero && Hud->Status().StartsWith(TEXT("Room "))) && Took < 20) return false;
		Test->TestTrue(FString::Printf(TEXT("Open gives a room's code: %s"), *Hud->Status()), Hud->Status().StartsWith(TEXT("Room ")));
		Test->TestTrue(TEXT("and its match has the player's hero"), Heroes.Num() == 1 && Hero);
		if (!Hero || !FParse::Value(FCommandLine::Get(), TEXT("-ArenaRoom="), Its->RoomFile)) return true;
		FFileHelper::SaveStringToFile(Hud->Status().Mid(5, 6), *Its->RoomFile);
		return Next();
	// The second player, in a game of its own (PurrArenaGuest/ArenaGuest.cpp)
	case 6:
		if (!Other && Took < 90) return false;
		if (!Test->TestTrue(TEXT("a second player, started beside this one, has a hero here"), Other && Other->Number == 1 && Heroes.Num() == 2)) return true;
		Its->At = Other->GetActorLocation();
		return Next();
	case 7:
		if (Other && !Other->Score && Took < 60) return false;
		Test->TestTrue(TEXT("which walks and scores as that player has it"), Other && Other->Score > 0 && Other->GetActorLocation().X > Its->At.X + 100 && !Hero->Score);
		return Next();
	case 8:
		if (Other && (Other->Score || !Other->GetActorLocation().Equals(Its->At, 5)) && Took < 20) return false; // Shown on its way there for a tick
		Test->TestTrue(TEXT("their Restart starts over here"), Other && !Other->Score && Other->GetActorLocation().Equals(Its->At, 5));
		return Next();
	case 9:
		if (Other && Took < 30) return false;
		Test->TestTrue(TEXT("and their hero goes when they leave"), Heroes.Num() == 1 && Hero);
		return Next();
	case 10:
		if (!Other && Took < 60) return false;
		Test->TestTrue(TEXT("they have one again once they join by the room's code"), Other && Heroes.Num() == 2);
		return Next();
	default:
		if (Other && Took < 30) return false;
		Test->TestTrue(TEXT("which goes too"), Heroes.Num() == 1 && Hero);
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArenaTest, "Purr.Arena", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FArenaTest::RunTest(const FString&)
{
	FAutomationEditorCommonUtils::LoadMap(TEXT("/Game/Arena"));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FArenaPlayed(this, MakeShared<FArenaPlay>()));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArenaLevelTest, "Purr.ArenaLevel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

// The plugin's own components are in the match where something has one, and the level alone may: the demo's code names none
bool FArenaLevelTest::RunTest(const FString&)
{
	FAutomationEditorCommonUtils::LoadMap(TEXT("/Game/Arena"));
	UWorld* World = GEditor->GetEditorWorldContext().World();
	const auto Has = [World]
	{
		FString Match;
		return FPurrBuild::Build(World) && FFileHelper::LoadFileToString(Match, *(FPaths::ProjectIntermediateDir() / TEXT("PurrSource/game.purr"))) && Match.Contains(TEXT("component UPurrChunkViewerComponent"));
	};
	const TArray<AArena*> Arenas = All<AArena>(World);
	if (!TestEqual(TEXT("the level's one arena"), Arenas.Num(), 1)) return true;
	TestFalse(TEXT("a match nothing views chunks in has no viewer"), Has());
	UPurrChunkViewerComponent* Viewer = NewObject<UPurrChunkViewerComponent>(Arenas[0], TEXT("Viewer"));
	Arenas[0]->AddInstanceComponent(Viewer);
	Viewer->RegisterComponent();
	TestTrue(TEXT("and has one once the level alone adds it"), Has());
	Viewer->DestroyComponent();
	FAutomationEditorCommonUtils::LoadMap(TEXT("/Game/Arena")); // As it was
	return true;
}
