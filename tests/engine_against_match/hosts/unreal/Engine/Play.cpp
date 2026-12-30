// The scenes as Unreal plays them: a world of its own, ticked as a game's is, with nothing of Cheetah in the project

#include "Play.h"

#include "AssetCompilingManager.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/WorldSettings.h"
#include "Simulated.h"

TMap<Against::FScenario*, Against::FPlayed> Against::Play(const TArray<FScenario*>& Level)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	Plain::In = World;
	int32 Ticks = 0;
	TMap<FScenario*, FPlayed> Out;
	for (int32 i = 0; i < Level.Num(); i++)
	{
		MakeIn(*Level[i], World);
		Ticks = FMath::Max(Ticks, Level[i]->Ticks());
		Out.Add(Level[i]);
	}
	TGuardValue<bool> AsAGame(GIsEditor, false); // In the editor a walker doesn't fall before the first second is over, and more of the like
	// A worker that blends a body reads an animation variable before or after the Actor's Tick writes it, as it comes
	for (const TCHAR* One : { TEXT("a.ParallelAnimUpdate"), TEXT("a.ParallelAnimEvaluation") }) IConsoleManager::Get().FindConsoleVariable(One)->Set(0);
	// A mesh the editor loads for the first time has no body until it's compiled, and what is made on it would fall. No game has that
	FAssetCompilingManager::Get().FinishAllCompilation();
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	World->GetWorldSettings()->NotifyMatchStarted();
	for (int32 At = 1; At <= Ticks; At++)
	{
		GFrameCounter++;
		World->Tick(LEVELTICK_All, Tick);
		for (FScenario* One : Level) if (At <= One->Ticks()) One->Read();
	}
	for (AActor* One : FActorRange(World)) One->RouteEndPlay(EEndPlayReason::LevelTransition);
	World->DestroyWorld(true);
	World->SetPhysicsScene(nullptr);
	GEngine->DestroyWorldContext(World);
	return Out;
}
