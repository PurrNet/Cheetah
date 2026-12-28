// Who plays the first game: its keys, and the menu's calls as docs/pages/getting-started.md has them. Told by the environment,
// as a Shipping game reads that too: FIRST_GAME_ROLE (alone, or first and second, whom the start flags put in a match; host and
// join, whose menu does, with the flags cleared), FIRST_GAME_SAID (the file of what it says) and FIRST_GAME_ROOM (the file the
// host puts the room's code in).
#include "Camera/CameraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/PlatformMisc.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"
#include "Mover.h"
#include "PurrMatch.h"

class FFirstGamePlayers : public FDefaultModuleImpl
{
public:
	virtual void StartupModule() override
	{
		Role = FPlatformMisc::GetEnvironmentVariable(TEXT("FIRST_GAME_ROLE"));
		Said = FPlatformMisc::GetEnvironmentVariable(TEXT("FIRST_GAME_SAID"));
		RoomFile = FPlatformMisc::GetEnvironmentVariable(TEXT("FIRST_GAME_ROOM"));
		if (!Role.IsEmpty()) FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FFirstGamePlayers::Tick));
	}

private:
	FString Role, Said, RoomFile, Words;
	int32 Step = 0;
	bool bFailed = false, bEditor = false;
	double Since = 0; // When this step began
	FVector At = FVector::ZeroVector;

	bool Check(bool bOk, const FString& What)
	{
		Words += (bOk ? TEXT("ok   ") : TEXT("FAIL ")) + What + TEXT("\n");
		bFailed |= !bOk;
		return bOk;
	}

	bool Next()
	{
		Step++;
		Since = FPlatformTime::Seconds();
		return true;
	}

	bool End()
	{
		Words += bFailed ? TEXT("FAILED\n") : TEXT("PASSED\n");
		FFileHelper::SaveStringToFile(Words, *Said);
		if (!bEditor) FPlatformMisc::RequestExitWithStatus(false, bFailed ? 1 : 0);
		return false;
	}

	bool Tick(float)
	{
		const double Now = FPlatformTime::Seconds();
		UWorld* World = nullptr;
		for (const FWorldContext& Context : GEngine ? GEngine->GetWorldContexts() : TIndirectArray<FWorldContext>())
		{
			if (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE) World = Context.World();
			bEditor |= Context.WorldType == EWorldType::PIE;
		}
		APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		if (!Since) Since = Now;
		const double Took = Now - Since;
		if (!Player) return Step || Took > 900 ? (Check(false, FString::Printf(TEXT("there's a player, at step %d"), Step)), End()) : true;
		UPurrMatch* Match = World->GetGameInstance()->GetSubsystem<UPurrMatch>();
		AMover *Mine = nullptr, *Other = nullptr;
		int32 Cubes = 0;
		for (AMover* Mover : TActorRange<AMover>(World))
		{
			Cubes++;
			(Mover->IsOwner() ? Mine : Other) = Mover;
		}
		const auto Key = [Player](const FKey& Of, EInputEvent Event) { Player->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Of, Event, 1.0f, false, 0)); };
		if (Step > 5 && Step < 8 && !(Mine && Other))
		{
			Check(false, FString::Printf(TEXT("both cubes stay, at step %d: %s"), Step, *Match->ReadStatus().Message));
			return End();
		}
		const bool bJoin = Role == TEXT("join"), bMenu = bJoin || Role == TEXT("host"), bHost = Role == TEXT("host") || Role == TEXT("first");
		switch (Step)
		{
		case 0: // The first Play fetches purr and builds the match
			if (bMenu)
			{
				if (Took < 3) return true;
				if (!Check(Cubes == 0 && Match->GetState() == EPurrSessionState::Offline, FString::Printf(TEXT("with the flags cleared there's no match and no cube (%d)"), Cubes))) return End();
				if (bHost) Check(Match->Open(), TEXT("Host: Open is taken"));
				else Step = 2; // Its cube comes with the host's match
				return Next();
			}
			if (!Mine && Took < (bEditor ? 900 : 120)) return true;
			if (!Check(Mine && Cubes <= (Role == TEXT("alone") ? 1 : 2), FString::Printf(TEXT("the start flags start a match, and this player has a cube (%d): %s"), Cubes, *Match->ReadStatus().Message))) return End();
			return Next();
		case 1:
			if (!Mine ? Took < 60 : Took < 1) return true;
			if (!Mine) return Check(false, FString::Printf(TEXT("this player has a cube: %s"), *Match->ReadStatus().Message)), End();
			Check(Mine->FindComponentByClass<UStaticMeshComponent>() != nullptr, TEXT("which is BP_Mover, with its Cube"));
			Check(Player->GetViewTarget() && Player->GetViewTarget()->IsA<ACameraActor>(), TEXT("seen by the level's camera"));
			At = Mine->GetActorLocation();
			// (either of two started together may come second)
			Check(FMath::Abs(At.X) < 1 && (FMath::Abs(At.Y) < 1 || (!bMenu && Role != TEXT("alone") && FMath::Abs(At.Y - 200) < 1)), FString::Printf(TEXT("in the middle, or beside whoever came first: %s"), *At.ToString()));
			Key(EKeys::Right, IE_Pressed);
			return Next();
		case 2:
			if (Took < 0.5) return true;
			Key(EKeys::Right, IE_Released);
			Check(Mine->GetActorLocation().Y > At.Y + 100, FString::Printf(TEXT("and the right arrow moves it: %s"), *Mine->GetActorLocation().ToString()));
			if (Role == TEXT("alone")) return End();
			if (!bMenu) Step = 3; // They meet with no code
			return Next();
		case 3:
		{
			if (bHost)
			{
				if (Match->GetRoom().IsEmpty() && Took < 40) return true;
				if (!Check(!Match->GetRoom().IsEmpty(), FString::Printf(TEXT("and gives a room's code: %s"), *Match->ReadStatus().Message))) return End();
				FFileHelper::SaveStringToFile(Match->GetRoom(), *RoomFile);
				return Next();
			}
			FString Code;
			if (!(FFileHelper::LoadFileToString(Code, *RoomFile, FFileHelper::EHashOptions::None, FILEREAD_Silent) && Code.Len() == 6) && Took < 240) return true;
			if (!Check(Code.Len() == 6 && Match->Join(Code), TEXT("Join: the code is taken"))) return End();
			return Next();
		}
		case 4:
			if (!(Mine && Other) && Took < (bHost ? 240 : 60)) return true;
			if (!Check(Mine && Other && Cubes == 2, FString::Printf(TEXT("now there are two cubes (%d): %s"), Cubes, *Match->ReadStatus().Message))) return End();
			return Next();
		case 5:
			if (Took < 2) return true;
			if (!(Mine && Other)) return Took < 10 || (Check(false, TEXT("both cubes stay")), End());
			At = Other->GetActorLocation();
			Key(bHost ? EKeys::Up : EKeys::Down, IE_Pressed);
			return Next();
		case 6: // Each moves its own its own way, and sees the other's go
			if (Took > 1) Key(bHost ? EKeys::Up : EKeys::Down, IE_Released);
			if ((bHost ? Other->GetActorLocation().X > At.X - 100 : Other->GetActorLocation().X < At.X + 100) && Took < 30) return true;
			Check(bHost ? Other->GetActorLocation().X < At.X - 100 : Other->GetActorLocation().X > At.X + 100, FString::Printf(TEXT("the other player's moves too: %s from %s"), *Other->GetActorLocation().ToString(), *At.ToString()));
			return Next();
		case 7:
			if (Took > 1) Key(bHost ? EKeys::Up : EKeys::Down, IE_Released);
			if (Took < 5) return true;
			Check(bHost ? Mine->GetActorLocation().X > 100 : Mine->GetActorLocation().X < -100, FString::Printf(TEXT("and its own went its own way: %s"), *Mine->GetActorLocation().ToString()));
			return Next();
		default:
			// Whoever joined leaves first: the host's own leaving would take its cube from one still looking
			return Took < 3 || (bHost && Other && Took < 60) || End();
		}
	}
};

IMPLEMENT_MODULE(FFirstGamePlayers, FirstGamePlayers);
