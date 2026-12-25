// A Purr Player Spawner of a level: where its players appear, and what the build says of one with no class

#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrPlayerSpawner.h"
#include "PurrTestCheck.h"
#include "spawner/Guest.h"

namespace
{
	APurrPlayerSpawner* Place(UWorld* World, const FTransform& At, UClass* Class)
	{
		APurrPlayerSpawner* Spawner = World->SpawnActor<APurrPlayerSpawner>();
		Spawner->SetActorTransform(At);
		Spawner->PlayerClass = Class;
		return Spawner;
	}
}

void CheckSpawner(UPurrMatch* Match, UWorld* World)
{
	// The 1st Player Start by name is where the first player goes, whichever was put there first
	APlayerStart* Starts[] = { World->SpawnActor<APlayerStart>(FVector(-900, 0, 0), FRotator::ZeroRotator), World->SpawnActor<APlayerStart>(FVector(500, 20, 90), FRotator(0, 45, 0)) };
	Starts[0]->Rename(TEXT("PurrStartB"));
	Starts[1]->Rename(TEXT("PurrStartA"));
	const FTransform Turned(FRotator(0, 90, 0), FVector(0, 0, 100));
	APurrPlayerSpawner* ByStarts = Place(World, Turned, AGuest::StaticClass());
	APurrPlayerSpawner* ByPoints = Place(World, Turned, AGuest::StaticClass());
	ByPoints->SpawnPoints = { FTransform(FVector(300, 0, 0)) };
	const APurrPlayerSpawner* Empty = Place(World, FTransform::Identity, nullptr);
	{
		const FListens Log;
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with player spawners builds, with no code that names them"));
		const FString Warned = FString::Printf(TEXT("%s has no Player Class, so it spawns nobody"), *Empty->GetActorNameOrLabel());
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      said: %s"), *Log.Said);
		const int32 At = Log.Said.Find(Warned);
		Check(At != INDEX_NONE && Log.Said.Find(Warned, ESearchCase::CaseSensitive, ESearchDir::FromStart, At + 1) == INDEX_NONE, TEXT("one with no Player Class is said, once"));
	}
	Check(ByStarts->SpawnPoints.IsEmpty() && ByPoints->SpawnPoints.Num() == 1, TEXT("the build leaves the level's spawners as they were"));
	for (int32 Frame = 0; Frame < 120 && Match->GetTick() < 10; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
	TArray<AGuest*> Guests;
	for (TActorIterator<AGuest> Guest(World); Guest; ++Guest)
	{
		Guests.Add(*Guest);
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      a guest at %s, %s, of player %d"), *Guest->GetActorLocation().ToString(), *Guest->GetActorRotation().ToString(), Guest->OwnerId.Number);
	}
	const auto Is = [&Guests](const FVector& At, float Yaw)
	{
		return Guests.ContainsByPredicate([&](const AGuest* Guest) { return Guest->GetActorLocation().Equals(At, 0.1) && FMath::IsNearlyEqual(Guest->GetActorRotation().Yaw, Yaw, 0.1) && Guest->OwnerId != FPlayerID(); });
	};
	Check(Guests.Num() == 2, TEXT("each spawner with a class gives the player one"));
	Check(Is(FVector(500, 20, 90), 45), TEXT("at the level's first Player Start where it has no points of its own"));
	Check(Is(FVector(0, 300, 100), 90), TEXT("at its own point, measured from it, where it has one"));
	Match->Stop();
	for (APlayerStart* Start : Starts)
	{
		Start->Destroy();
	}
}
