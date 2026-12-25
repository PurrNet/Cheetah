#include "PurrCrowdCommandlet.h"

#include "Components/StaticMeshComponent.h"
#include "Crowd.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Modules/ModuleManager.h"
#include "PurrMatch.h"
#include "PurrSettings.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, PurrCrowd, "PurrCrowd");

static bool bFailed = false;

static void Check(bool bOk, const FString& What)
{
	UE_LOG(LogTemp, Display, TEXT("PURR_CROWD %s %s"), bOk ? TEXT("ok  ") : TEXT("FAIL"), *What);
	bFailed |= !bOk;
}

template <typename F> static double Timed(F&& What)
{
	const uint64 From = FPlatformTime::Cycles64();
	What();
	return FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - From) * 1000;
}

static double Frame(UPurrMatch* Match, float Seconds)
{
	return Timed([&] { Match->Advance(Seconds); });
}

static FString Said(TArray<double>& Took)
{
	Took.Sort();
	return Took.Num() ? FString::Printf(TEXT("%.0f us (p95 %.0f)"), Took[(Took.Num() - 1) / 2], Took[int32((Took.Num() - 1) * 0.95)]) : FString(TEXT("none"));
}

// 120 frames at 120 a second of a match that ticks 60 times
static void Scene(UPurrMatch* Match, const FString& Name)
{
	TArray<double> Took[2];
	for (int32 i = -30; i < 120; i++)
	{
		const int32 Before = Match->GetTick();
		const double One = Frame(Match, 1 / 120.0f);
		if (i >= 0)
		{
			Took[Match->GetTick() != Before].Add(One);
		}
	}
	const FString Ticked = Said(Took[1]), Between = Said(Took[0]);
	UE_LOG(LogTemp, Display, TEXT("PURR_CROWD [measured] %s: a frame with a tick %s, one without %s"), *Name, *Ticked, *Between);
}

static void Tell(UPurrMatch* Match, const TCHAR* Command, int32 Value)
{
	const TArray<FPurrEntity> Its = Match->FindAll("ACrowd");
	Purr::FArgument Given;
	Given.Add(Value);
	FString Why;
	if (Its.Num() != 1 || !Match->Command(Its[0], Command, { Given }, Why))
	{
		Check(false, FString::Printf(TEXT("%s: %s"), Command, *Why));
	}
}

static void Agrees(UPurrMatch* Match, const FString& Name)
{
	int32 Same = 0, All = 0;
	for (const FPurrEntity& One : Match->FindAll("AWalker"))
	{
		const AWalker* Walker = Cast<AWalker>(Match->GetActor(One));
		int32 Steps = -1;
		Match->Read(One, "AWalker", "Steps", Steps);
		All++;
		Same += Walker && Walker->Steps == Steps && FMath::IsNearlyEqual(Walker->GetActorLocation().Z, Steps * 0.5, 0.01);
	}
	Check(All == 10000 && Same == All, FString::Printf(TEXT("%s, %d of %d Actors have what the match says"), *Name, Same, All));
}

static void Scenes(UPurrMatch* Match, const TCHAR* Which)
{
	Tell(Match, TEXT("ACrowd_Walk"), 0);
	Scene(Match, FString(Which) + TEXT(", standing"));
	Tell(Match, TEXT("ACrowd_Walk"), 100);
	Scene(Match, FString(Which) + TEXT(", one in 100 walking"));
	Tell(Match, TEXT("ACrowd_Walk"), 1);
	Scene(Match, FString(Which) + TEXT(", walking"));
	Tell(Match, TEXT("ACrowd_Walk"), 0);
	for (int32 i = 0; i < 60; i++) Frame(Match, 1 / 60.0f);
	Agrees(Match, Which);

	// Unreal's own part of a frame in which all walk: they're moved, and back
	TArray<ASimulatedActor*> All;
	for (const FPurrEntity& One : Match->FindAll("AWalker")) All.Add(Match->GetActor(One));
	TArray<double> Took;
	for (int32 Round = 0; Round < 40; Round++)
	{
		Took.Add(Timed([&]
		{
			for (ASimulatedActor* One : All)
			{
				FTransform At = One->GetActorTransform();
				At.AddToTranslation(FVector(0, 0, Round % 2 ? -1 : 1));
				One->SetActorTransform(At, false, nullptr, ETeleportType::TeleportPhysics);
			}
		}));
	}
	const FString Set = Said(Took);
	UE_LOG(LogTemp, Display, TEXT("PURR_CROWD [measured] %s, each set to another place by hand: %s"), Which, *Set);
}

// As a Blueprint's Spawn Actor node does it
static void Spawn(UWorld* World, int32 Count, TArray<AActor*>& All)
{
	for (int32 i = 0; i < Count; i++)
	{
		const FTransform At(FVector(i * 200, 0, 100));
		APlain* One = World->SpawnActorDeferred<APlain>(APlain::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		One->FinishSpawning(At);
		All.Add(One);
	}
}

static void Destroy(TArray<AActor*>& All)
{
	for (AActor* One : All) One->Destroy();
	All.Reset();
}

// What Unreal takes for 1,000 Actors of no match that come and go
static void Plain(UWorld* World, const TCHAR* Where)
{
	TArray<double> Came, Went;
	TArray<AActor*> All;
	for (int32 Round = 0; Round < 10; Round++)
	{
		Came.Add(Timed([&] { Spawn(World, 1000, All); }));
		Went.Add(Timed([&] { Destroy(All); }));
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	}
	const FString Coming = Said(Came), Going = Said(Went);
	UE_LOG(LogTemp, Display, TEXT("PURR_CROWD [measured] by hand, %s, 1,000 come %s and go %s"), Where, *Coming, *Going);
}

// 10,000 Actors that a game shows itself, at rest. One that other code moves stands there until the match moves it
static void Given(UPurrMatch* Match, UWorld* World)
{
	TArray<AActor*> All;
	Spawn(World, 10000, All);
	const TArray<FPurrEntity> Walkers = Match->FindAll("AWalker");
	for (int32 i = 0; i < Walkers.Num(); i++) Match->Show(Walkers[i], All[i]);
	Scene(Match, TEXT("10,000 more given to UPurrMatch::Show, standing"));
	const auto Placed = [&](int32 From)
	{
		int32 Same = 0;
		for (int32 i = From; i < Walkers.Num(); i++) Same += All[i]->GetActorLocation().Equals(Match->GetActor(Walkers[i])->GetActorLocation(), 0.001);
		return Same == Walkers.Num() - From;
	};
	Check(Placed(0), TEXT("each is where the match has its entity"));
	const FVector Away(1, 2, 3);
	All[0]->SetActorLocation(Away);
	for (int32 i = 0; i < 10; i++) Frame(Match, 1 / 60.0f);
	Check(All[0]->GetActorLocation() == Away && Placed(1), TEXT("one that other code moved stands there, as its entity does"));
	Tell(Match, TEXT("ACrowd_Walk"), 1);
	for (int32 i = 0; i < 30; i++) Frame(Match, 1 / 60.0f);
	Check(Placed(0), TEXT("...until the match moves the entity"));
	Scene(Match, TEXT("10,000 more given to UPurrMatch::Show, walking"));
	Tell(Match, TEXT("ACrowd_Walk"), 0);
	for (int32 i = 0; i < 60; i++) Frame(Match, 1 / 60.0f);
	Destroy(All);
	Frame(Match, 1 / 60.0f);
}

// A frame of the whole world, the match's among it: as the Actors are left, which have no Tick, then with each told to tick
static void Ticks(UPurrMatch* Match, UWorld* World)
{
	const TArray<FPurrEntity> Walkers = Match->FindAll("AWalker");
	Check(Walkers.Num() && Match->GetActor(Walkers[0])->HasActorBegunPlay() && Match->GetActor(Walkers[0])->PrimaryActorTick.IsTickFunctionRegistered(), TEXT("they have begun play"));
	for (const bool bTold : { false, true })
	{
		if (bTold) for (const FPurrEntity& One : Walkers) Match->GetActor(One)->SetActorTickEnabled(true);
		TArray<double> Took;
		for (int32 i = -20; i < 60; i++)
		{
			GFrameCounter++;
			const double One = Timed([&] { World->Tick(LEVELTICK_All, 1 / 120.0f); });
			if (i >= 0) Took.Add(One);
		}
		const FString All = Said(Took);
		UE_LOG(LogTemp, Display, TEXT("PURR_CROWD [measured] a frame of the world, 10,000 Actors standing %s: %s"), bTold ? TEXT("told to tick") : TEXT("as they are"), *All);
	}
}

// A match of its own, with something to see on each: a cube, with the collision a mesh comes with, or none of Unreal's as with
// Unreal Collision off in the project's settings. Each has it before its components are registered, as one of its class's
static void Cubes(UPurrMatch* Match, UWorld* World, const FString& Folder, bool bUnrealCollision, const TCHAR* Which)
{
	TGuardValue<bool> Kept(GetMutableDefault<UPurrSettings>()->bUnrealCollision, bUnrealCollision);
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	const FDelegateHandle Making = World->AddOnActorPreSpawnInitialization(FOnActorSpawned::FDelegate::CreateLambda([Cube](AActor* One)
	{
		if (!One->IsA<AWalker>()) return;
		UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(One);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetupAttachment(One->GetRootComponent());
	}));
	Check(Match->Start(Folder), FString::Printf(TEXT("%s: the match starts"), Which));
	double First = 0;
	for (int32 i = 0; i < 10; i++) First = FMath::Max(First, Frame(Match, 1 / 60.0f));
	UE_LOG(LogTemp, Display, TEXT("PURR_CROWD [measured] %s, all made: %.0f us"), Which, First);
	int32 Bodies = 0, Meshes = 0;
	for (const FPurrEntity& One : Match->FindAll("AWalker"))
	{
		const UStaticMeshComponent* Mesh = Match->GetActor(One)->FindComponentByClass<UStaticMeshComponent>();
		Meshes += Mesh && Mesh->IsRegistered();
		Bodies += Mesh && Mesh->IsPhysicsStateCreated();
	}
	Check(Meshes == 10000 && Bodies == (bUnrealCollision ? 10000 : 0), FString::Printf(TEXT("%s: %d cubes, %d with a body of Unreal's"), Which, Meshes, Bodies));
	Scenes(Match, Which);
	Match->Stop();
	World->RemoveOnActorPreSpawnInitialization(Making);
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
}

int32 UPurrCrowdCommandlet::Main(const FString& Params)
{
	FString Folder;
	FParse::Value(*Params, TEXT("Game="), Folder);
	UGameInstance* Game = NewObject<UGameInstance>(GEngine);
	Game->InitializeStandalone();
	UWorld* World = Game->GetWorld();
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay(); // A game mode's, which this world has none of
	Plain(World, TEXT("in an empty world"));
	UPurrMatch* Match = Game->GetSubsystem<UPurrMatch>();
	Check(Match->Start(Folder), TEXT("the match starts"));
	double First = 0;
	for (int32 i = 0; i < 10; i++) First = FMath::Max(First, Frame(Match, 1 / 60.0f));
	UE_LOG(LogTemp, Display, TEXT("PURR_CROWD [measured] the first 10,001 Actors made: %.0f us"), First);
	Scenes(Match, TEXT("10,000 Actors"));
	Ticks(Match, World);
	Plain(World, TEXT("beside 10,000 of a match"));
	Given(Match, World);

	TArray<double> Came, Went;
	for (int32 Round = 0; Round < 10; Round++)
	{
		Tell(Match, TEXT("ACrowd_Bring"), 1000);
		int32 Guests = 0;
		for (int32 i = 0; i < 90; i++)
		{
			const double One = Frame(Match, 1 / 60.0f);
			const int32 Now = Match->FindAll("AGuest").Num();
			if (Now == 1000 && !Guests) Came.Add(One);
			if (!Now && Guests == 1000) Went.Add(One);
			Guests = Now;
		}
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	}
	Check(Came.Num() == 10 && Went.Num() == 10, TEXT("a thousand came and went at once, ten times"));
	const FString Coming = Said(Came), Going = Said(Went);
	UE_LOG(LogTemp, Display, TEXT("PURR_CROWD [measured] a frame in which 1,000 come %s, one in which they go %s"), *Coming, *Going);

	Match->Stop();
	Cubes(Match, World, Folder, true, TEXT("10,000 Actors with a cube"));
	Cubes(Match, World, Folder, false, TEXT("10,000 Actors with a cube, Unreal Collision off"));
	World->EndPlay(EEndPlayReason::Quit);
	Game->Shutdown();
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	UE_LOG(LogTemp, Display, TEXT("PURR_CROWD %s"), bFailed ? TEXT("FAILED") : TEXT("PASSED"));
	return bFailed ? 1 : 0;
}
