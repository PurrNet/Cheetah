// The arena's second player: a game of its own, as Play's Standalone Game starts one, told -ArenaJoin=<file>, which has the
// room's code once the first has opened it (PurrArenaCheck/ArenaTest.cpp). It meets the first by itself, walks, shoots a
// target down, starts everything over and leaves, and joins again by the code.
#include "Arena.h"
#include "ArenaHud.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Hero.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Modules/ModuleManager.h"

class FPurrArenaGuest : public FDefaultModuleImpl
{
public:
	virtual void StartupModule() override
	{
		if (FParse::Value(FCommandLine::Get(), TEXT("-ArenaJoin="), File))
		{
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FPurrArenaGuest::Tick));
		}
	}

private:
	FString File, Code;
	int32 Step = 0, Failed = 0;
	double Since = 0; // When this step began
	FVector At = FVector::ZeroVector;

	bool Check(bool bOk, const FString& What)
	{
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST %s %s"), bOk ? TEXT("ok  ") : TEXT("FAIL"), *What);
		Failed += !bOk;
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
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST %s"), Failed ? TEXT("FAILED") : TEXT("PASSED"));
		FPlatformMisc::RequestExitWithStatus(false, Failed ? 1 : 0);
		return false;
	}

	bool Tick(float)
	{
		const double Now = FPlatformTime::Seconds();
		if (!Since) Since = Now;
		const double Took = Now - Since;
		UWorld* World = nullptr;
		for (const FWorldContext& Context : GEngine ? GEngine->GetWorldContexts() : TIndirectArray<FWorldContext>())
		{
			if (Context.WorldType == EWorldType::Game) World = Context.World();
		}
		APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
		AArenaHud* Hud = Player ? Cast<AArenaHud>(Player->GetHUD()) : nullptr;
		AHero *Mine = nullptr, *Other = nullptr;
		int32 Heroes = 0;
		if (Hud)
		{
			for (AHero* Hero : TActorRange<AHero>(World))
			{
				Heroes++;
				(Hero->IsOwner() ? Mine : Other) = Hero;
			}
		}
		const auto Key = [Player](const FKey& Of, EInputEvent Event) { Player->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Of, Event, 1.0f, false, 0)); };
		if (Step > 0 && Step < 7 && !(Mine && Other))
		{
			Check(false, FString::Printf(TEXT("both heroes stay, at step %d: %s"), Step, Hud ? *Hud->Status() : TEXT("no panel")));
			return End();
		}
		switch (Step)
		{
		case 0:
			if (!(Mine && Other) && Took < 60) return true;
			if (!Check(Mine && Other && Heroes == 2 && Mine->Number == 1 && Other->Number == 0, FString::Printf(TEXT("a game started beside the editor is in its room by itself, with a second hero: %s"), Hud ? *Hud->Status() : TEXT("no panel")))) return End();
			return Next();
		case 1:
			if (Took < 1) return true; // It lands first
			At = Mine->GetActorLocation();
			Key(EKeys::W, IE_Pressed);
			return Next();
		case 2:
			if (Took < 0.5) return true;
			Key(EKeys::W, IE_Released);
			Check(Mine->GetActorLocation().X > At.X + 100, FString::Printf(TEXT("W walks its own: %s from %s"), *Mine->GetActorLocation().ToString(), *At.ToString()));
			Key(EKeys::SpaceBar, IE_Pressed);
			return Next();
		case 3:
			if (!Mine->Score && Took < 40) return true;
			Key(EKeys::SpaceBar, IE_Released);
			Check(Mine->Score > 0, FString::Printf(TEXT("and Space shoots a target down: %d after %.1f s"), Mine->Score, Took));
			return Next();
		case 4:
			if (Took < 3) return true; // The other has seen it
			Hud->Restart();
			return Next();
		case 5:
			if ((Mine->Score || !Mine->GetActorLocation().Equals(At, 5)) && Took < 10) return true;
			Check(!Mine->Score && Mine->GetActorLocation().Equals(At, 5), TEXT("Restart starts over for both"));
			return Next();
		case 6:
			if (Took < 3) return true;
			Hud->Leave();
			return Next();
		case 7:
			if (Took < 5) return true; // The other has seen it go
			if (!Check(Hud && Hud->Status().StartsWith(TEXT("Not in a match")), FString::Printf(TEXT("Leave leaves it in no match: %s"), Hud ? *Hud->Status() : TEXT("no panel")))) return End();
			FFileHelper::LoadFileToString(Code, *File);
			Hud->Join(Code);
			return Next();
		case 8:
			// (the heroes of the match it left are shown until this one's are)
			if (!(Mine && Other && Hud->Status().StartsWith(TEXT("Room "))) && Took < 30) return true;
			if (!Check(Mine && Other && Heroes == 2 && Hud->Status().StartsWith(TEXT("Room ") + Code), FString::Printf(TEXT("and the room's code brings it back: %s"), Hud ? *Hud->Status() : TEXT("no panel")))) return End();
			return Next();
		case 9:
			if (Took < 3) return true;
			Hud->Leave();
			return Next();
		default:
			return Took < 1 || End();
		}
	}
};

IMPLEMENT_MODULE(FPurrArenaGuest, PurrArenaGuest);
