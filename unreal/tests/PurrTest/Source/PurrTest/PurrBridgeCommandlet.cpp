#include "PurrBridgeCommandlet.h"

#include "Async/Async.h"
#include "Containers/ArrayView.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "InputActionValue.h"
#include "Modules/ModuleManager.h"
#include "Misc/FileHelper.h"
#include "PurrJoinTest.h"
#include "PurrMatch.h"
#include "PurrSettings.h"
#include "PurrTestCheck.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, PurrTest, "PurrTest");

static int32 Failed = 0;

void Check(bool bOk, const TCHAR* What)
{
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST %s %s"), bOk ? TEXT("ok  ") : TEXT("FAIL"), What);
	Failed += bOk ? 0 : 1;
}

static AActor* Stand(UWorld* World)
{
	AActor* Actor = World->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Actor);
	Actor->SetRootComponent(Root);
	Root->RegisterComponent();
	return Actor;
}

// Plain native C++. A view borrows the caller's storage before the game instance exists.
static void Scale(TArrayView<float> Xs)
{
	for (float& X : Xs) X *= 2.0f;
}

static float Build(const TArray<float>& Values)
{
	Check(!IsInGameThread(), TEXT("long work runs on the thread pool"));
	float Sum = 0.0f;
	for (float Value : Values) Sum += Value;
	return Sum;
}

int32 UPurrBridgeCommandlet::Main(const FString& Params)
{
	TArray<float> Heights = { 0.25f, -2.0f, 3.0f };
	Scale(Heights);
	Check(Heights[0] == 0.5f && Heights[1] == -4.0f && Heights[2] == 6.0f, TEXT("native array view before the match"));
	TArray<float> Values = { 1.5f, 2.0f, 4.0f };
	auto Built = Async(EAsyncExecution::ThreadPool, [Values = MoveTemp(Values)] { return Build(Values); });
	// Only the commandlet waits here. Frame code consumes the value once IsReady() is true.
	Check(Built.Get() == 7.5f, TEXT("thread pool owns its inputs before the match"));
	FString Folder;
	FParse::Value(*Params, TEXT("Game="), Folder);
	GetMutableDefault<UPurrSettings>()->HostingMode = EPurrHostingMode::PlayerHosted; // CheckRooms has the Consensus rooms
	FString FetchServer;
	if (FParse::Value(*Params, TEXT("Fetch="), FetchServer))
	{
		CheckFetch(FetchServer);
	}
	UGameInstance* Game = NewObject<UGameInstance>(GEngine);
	Game->InitializeStandalone();
	UWorld* World = Game->GetWorld();
	TestAction(TEXT("IA_Lift"), EInputActionValueType::Axis1D); // Every match the project's own C++ makes reads it
	FString Rooms, Secrets;
	if (FParse::Value(*Params, TEXT("Secrets="), Secrets))
	{
		FParse::Value(*Params, TEXT("ProjectKey="), GetMutableDefault<UPurrSettings>()->ProjectKey);
		World->InitializeActorsForPlay(FURL()); // Else no Actor of it runs a script
		World->BeginPlay();
		CheckSecrets(Game, World, Secrets, FParse::Param(*Params, TEXT("Join")));
		Game->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST %s"), Failed ? TEXT("FAILED") : TEXT("PASSED"));
		return Failed ? 1 : 0;
	}
	if (FParse::Value(*Params, TEXT("Rooms="), Rooms))
	{
		FParse::Value(*Params, TEXT("ProjectKey="), GetMutableDefault<UPurrSettings>()->ProjectKey);
		CheckRooms(Game->GetSubsystem<UPurrMatch>(), Folder, Rooms);
		Game->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST %s"), Failed ? TEXT("FAILED") : TEXT("PASSED"));
		return Failed ? 1 : 0;
	}
	FString Room2;
	if (FParse::Value(*Params, TEXT("Room2="), Room2))
	{
		FParse::Value(*Params, TEXT("ProjectKey="), GetMutableDefault<UPurrSettings>()->ProjectKey);
		GetMutableDefault<UPurrSettings>()->Authenticator = UWordAuthenticator::StaticClass();
	}
	if (FParse::Param(*Params, TEXT("Join")))
	{
		CheckJoin(Game->GetSubsystem<UPurrMatch>(), Folder, Room2);
		Game->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST %s"), Failed ? TEXT("FAILED") : TEXT("PASSED"));
		return Failed ? 1 : 0;
	}
	if (FParse::Param(*Params, TEXT("Play")))
	{
		FString Only, Share;
		FParse::Value(*Params, TEXT("Only="), Only, false);
		FParse::Value(*Params, TEXT("Share="), Share, false);
		const bool bFirst = Only.IsEmpty() && (Share.IsEmpty() || Share.StartsWith(TEXT("1/")));
		SaveStreamedLevel(); // What the project's C++ streams
		if (Share == TEXT("rest")) // All that what comes after Play's checks needs of them
		{
			Game->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST %s"), Failed ? TEXT("FAILED") : TEXT("PASSED"));
			return Failed ? 1 : 0;
		}
		if (bFirst)
		{
			CheckPackages();
		}
		World->InitializeActorsForPlay(FURL()); // Else no Actor of it runs a script
		World->BeginPlay();
		if (bFirst)
		{
			CheckPlay(Game, World);
		}
		CheckBlueprints(Game, World, Only, Share);
		Game->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST %s"), Failed ? TEXT("FAILED") : TEXT("PASSED"));
		return Failed ? 1 : 0;
	}
	UPurrMatch* Match = Game->GetSubsystem<UPurrMatch>();
	Check(Match != nullptr && World != nullptr, TEXT("a game instance has the match's subsystem"));
	Check(Match->Start(Folder) && Match->IsRunning(), TEXT("the match starts"));

	Match->Advance(1.0f / 60.0f);
	for (int32 Frame = 0; Frame < 10; Frame++)
	{
		Match->Advance(1.0f / 60.0f);
	}
	const TArray<FPurrEntity> Carts = Match->FindAll("Cart"), Riders = Match->FindAll("Rider");
	Check(Carts.Num() == 1 && Riders.Num() == 1, TEXT("the cart and the rider are found by their components"));
	if (Carts.Num() != 1 || Riders.Num() != 1)
	{
		return 1;
	}
	const TArray<FPurrEntity> Poses = Match->FindAll("Transform");
	Check(Poses.Num() == 2 && Poses[0] == Carts[0] && Poses[1] == Riders[0], TEXT("FindAll keeps entity order before any Show"));
	Check(Match->FindAll("Nothing").IsEmpty(), TEXT("unknown components select no entities"));
	AActor* Cart = Stand(World);
	AActor* Rider = Stand(World);
	Match->Show(Carts[0], Cart);
	Match->Show(Riders[0], Rider);
	for (int32 Frame = 0; Frame < 120; Frame++)
	{
		Match->Advance(1.0f / 60.0f);
	}
	int32 Ticks = 0;
	Check(Match->Read(Carts[0], "Cart", "ticks", Ticks) && Ticks >= 120 && Match->GetTick() >= 120, TEXT("the match runs its ticks"));
	TArray<int32> AllTicks;
	Check(Match->CopyTo("Cart", "ticks", AllTicks) == 1 && AllTicks[0] == Ticks, TEXT("the whole column matches the entity"));
	Check(Match->CopyTo("Cart", "missing", AllTicks) == INDEX_NONE && AllTicks.Num() == 1, TEXT("invalid columns leave the buffer intact"));
	int32 Visited = 0;
	Check(Match->Read<int32>("Cart", "ticks", [&Visited](const auto& Values)
	{
		for (int32 I = 0; I < Values.Num(); I++) Visited += Values[I];
	}) && Visited == Ticks, TEXT("a callback reads the frame directly"));
	const FVector At = Cart->GetActorLocation();
	Check(FMath::Abs(At.X - Ticks / 60.0) < 0.05 && At.Y == 2.0, TEXT("the cart's Actor is where its ticks took it"));
	Check(Rider->GetActorLocation().Equals(At + FVector(0, 6, 0), 0.001) && Rider->GetActorScale3D().Equals(FVector(2), 0.001),
		TEXT("the rider's Actor rides it, turned and scaled as the cart is"));

	// Four frames a tick: each moves the cart by its own share, with no frame at rest and no step of a whole tick
	double Least = 1.0, Most = 0.0;
	for (int32 Frame = 0; Frame < 80; Frame++)
	{
		const double Before = Cart->GetActorLocation().X;
		Match->Advance(1.0f / 240.0f);
		const double Step = Cart->GetActorLocation().X - Before;
		if (Frame >= 8) // The frame's length just changed
		{
			Least = FMath::Min(Least, Step);
			Most = FMath::Max(Most, Step);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      steps from %f to %f, a frame's share is %f"), Least, Most, 1 / 240.0);
	Check(Least > 0.9 / 240 && Most < 1.1 / 240, TEXT("between ticks the Actor moves smoothly"));

	// A player's devices, as Unreal's viewport says them to its player: held for 10 frames, taps within one, then nothing
	APlayerController* Player = World->SpawnActor<APlayerController>();
	Player->PlayerInput = NewObject<UPlayerInput>(Player);
	Match->UseInputOf(Player);
	auto Say = [Player](const FKey& Key, EInputEvent Event, float Amount)
	{
		Player->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Key, Event, Amount, false, 0));
	};
	for (int32 Frame = 0; Frame < 30; Frame++)
	{
		if (Frame == 0 || Frame == 10)
		{
			for (const FKey& Key : { EKeys::W, EKeys::LeftMouseButton, EKeys::Gamepad_FaceButton_Bottom })
			{
				Say(Key, Frame == 0 ? IE_Pressed : IE_Released, Frame == 0 ? 1.0f : 0.0f);
			}
		}
		if (Frame < 10)
		{
			Player->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::Gamepad_LeftX, 0.5f, 1 / 60.0f, 1, 0));
			Player->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::Gamepad_LeftY, 0.75f, 1 / 60.0f, 1, 0));
		}
		if (Frame == 20)
		{
			Say(EKeys::W, IE_Pressed, 1.0f);
			Say(EKeys::W, IE_Released, 0.0f);
			const FTouchId Finger(INPUTDEVICEID_NONE, ETouchIndex::Touch2);
			Player->PlayerInput->InputTouch(Finger, ETouchType::Began, FVector2D(40, 50), 1.0f, 0);
			Player->PlayerInput->InputTouch(Finger, ETouchType::Ended, FVector2D(40, 50), 0.0f, 0);
		}
		Player->PlayerInput->ProcessInputStack({}, 1.0f / 60.0f, false);
		Match->Advance(1.0f / 60.0f);
	}
	int32 Going = 0, Clicks = 0, Souths = 0, Taps = 0;
	FVector2f Stick = FVector2f::ZeroVector;
	for (const FPurrEntity& Hand : Match->FindAll("Hand"))
	{
		Match->Read(Hand, "Hand", "going", Going);
		Match->Read(Hand, "Hand", "clicks", Clicks);
		Match->Read(Hand, "Hand", "souths", Souths);
		Match->Read(Hand, "Hand", "taps", Taps);
		Match->Read(Hand, "Hand", "stick", Stick);
	}
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST      going %d clicks %d souths %d taps %d stick %s"), Going, Clicks, Souths, Taps, *Stick.ToString());
	Check(Going >= 10 && Going <= 13, TEXT("a key held in Unreal is held in the match, and a tap within a frame isn't lost"));
	Check(Clicks >= 9 && Clicks <= 11 && Souths >= 9 && Souths <= 11, TEXT("a mouse's and a gamepad's button too"));
	Check(Stick.Equals(FVector2f(0.5f, 0.75f), 0.01f), TEXT("a stick pushed up is up"));
	Check(Taps >= 1 && Taps <= 2, TEXT("a finger's tap within a frame isn't lost"));
	const FVector Last = Cart->GetActorLocation();
	Match->Stop();
	Match->Advance(1.0f);
	Check(!Match->IsRunning() && Cart->GetActorLocation() == Last, TEXT("stopped, its Actors stay where they are"));
	Check(Match->FindAll("Cart").IsEmpty(), TEXT("stopping releases the current rows"));

	// Two machines: this one opens its match in a room of PurrLay's, whose code goes into the file run.mjs waits for, and
	// the native bridge joins it (unreal/native/tests/bridge.c), walks, and leaves
	FString RoomFile;
	if (FParse::Value(*Params, TEXT("Room="), RoomFile))
	{
		FParse::Value(*Params, TEXT("ProjectKey="), GetMutableDefault<UPurrSettings>()->ProjectKey);
		// The hosting player proves an identity before either room opens.
		UWordAuthenticator::Word = TEXT("host");
		Match->UseInputOf(nullptr);
		Check(Match->Start(Folder), TEXT("the match starts again"));
		Match->Advance(1.0f / 60.0f);
		Check(Match->Open() && Match->IsServer(), TEXT("its match can be opened"));
		FString Room;
		int32 Hands = 0, Others = 0, Walked = 0;
		const double Until = FPlatformTime::Seconds() + 40.0;
		while (FPlatformTime::Seconds() < Until && !(Hands == 2 && Walked > 60))
		{
			FPlatformProcess::Sleep(0.01f);
			FTSTicker::GetCoreTicker().Tick(0.01f); // What the authenticator answers with
			Match->Advance(0.01f);
			if (Room.IsEmpty() && !Match->GetRoom().IsEmpty())
			{
				Room = Match->GetRoom();
				FFileHelper::SaveStringToFile(Room, *RoomFile);
			}
			Hands = Others = 0;
			for (const FPurrEntity& Hand : Match->FindAll("Hand"))
			{
				Hands++;
				if (!Match->IsMine(Hand))
				{
					Others++;
					Match->Read(Hand, "Hand", "going", Walked);
				}
			}
		}
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      room %s, %d hands, the other walked %d ticks"), *Room, Hands, Walked);
		Check(Room.Len() == 6, TEXT("PurrLay gives the match a room's code"));
		Check(Hands == 2 && Others == 1 && Walked > 60, TEXT("another machine joins by it, and its input is played here"));
		// The other goes on for a moment, so it sees its ticks confirmed before this match ends
		for (int32 Frame = 0; Frame < 200; Frame++)
		{
			FPlatformProcess::Sleep(0.01f);
			Match->Advance(0.01f);
		}
		Match->Stop();
		CheckHost(Match, Folder, Room2);
	}
	Game->Shutdown();
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	UE_LOG(LogTemp, Display, TEXT("PURR_TEST %s"), Failed ? TEXT("FAILED") : TEXT("PASSED"));
	return Failed ? 1 : 0;
}
