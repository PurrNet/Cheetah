// A save made before an update of the game deleted an Actor from the level and added one: each Actor still in the level shows
// what the save has of it, by its name, and only the deleted one is made anew

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "Simulated.h"

void CheckOldSave(UPurrMatch* Match, UWorld* World)
{
	FFlowDrawing Draw(TEXT("BP_Notice"), ASimulatedActor::StaticClass());
	Draw.Variable(TEXT("Mark"), FDrawing::Type(S::PC_Int));
	Draw.Variable(TEXT("Ticks"), FDrawing::Type(S::PC_Int));
	Draw.Variable(TEXT("Load"), FDrawing::Type(S::PC_Object, AStaticMeshActor::StaticClass()));
	Draw.Compile();
	Draw.From(Draw.Event(TEXT("SimulatedTick")));
	Draw.Grow(TEXT("Ticks"));
	UEdGraphNode* Put = Draw.Do(Draw.Call(AActor::StaticClass(), TEXT("K2_SetActorLocation"))); // Its load, a mesh, to where it is
	Draw.Wire(Draw.Get(TEXT("Load")), TEXT("Load"), Put, TEXT("self"));
	Draw.Wire(Draw.Call(AActor::StaticClass(), TEXT("K2_GetActorLocation")), TEXT("ReturnValue"), Put, TEXT("NewLocation"));
	UClass* const SignIs = Draw.Compile();

	// A lamp, a door and a chest, and what the update adds
	enum { Lamp, Door, Chest, Added, All };
	TWeakObjectPtr<ASimulatedActor> Signs[All];
	TWeakObjectPtr<AStaticMeshActor> Loads[All];
	const auto Place = [&](int32 Which)
	{
		Signs[Which] = World->SpawnActor<ASimulatedActor>(SignIs, FVector(1000 * (Which + 1), 0, 0), FRotator::ZeroRotator);
		Loads[Which] = World->SpawnActor<AStaticMeshActor>(FVector(1000 * (Which + 1), 5000, 0), FRotator::ZeroRotator);
		Loads[Which]->SetMobility(EComponentMobility::Movable);
		Loads[Which]->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		*CastFieldChecked<FIntProperty>(SignIs->FindPropertyByName(TEXT("Mark")))->ContainerPtrToValuePtr<int32>(Signs[Which].Get()) = Which + 1;
		CastFieldChecked<FObjectProperty>(SignIs->FindPropertyByName(TEXT("Load")))->SetObjectPropertyValue_InContainer(Signs[Which].Get(), Loads[Which].Get());
	};
	const auto Goes = [Match](int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
	};
	const auto Shows = [&](int32 Which) // Its own of the match: what it is, and where, and the mesh it points at
	{
		const FVector At(1000 * (Which + 1), 0, 0);
		const bool bIs = Signs[Which].IsValid() && Read<int32>(Signs[Which].Get(), TEXT("Mark")) == Which + 1 && Signs[Which]->GetActorLocation().Equals(At, 0.1) && Loads[Which].IsValid() && Loads[Which]->GetActorLocation().Equals(At, 0.1);
		if (!bIs)
		{
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %d shows %d at %s, its mesh at %s"), Which + 1, Signs[Which].IsValid() ? Read<int32>(Signs[Which].Get(), TEXT("Mark")) : 0,
				Signs[Which].IsValid() ? *Signs[Which]->GetActorLocation().ToString() : TEXT("nowhere"), Loads[Which].IsValid() ? *Loads[Which]->GetActorLocation().ToString() : TEXT("nowhere"));
		}
		return bIs;
	};
	const auto Anew = [&] // The marks of those seen that no Actor of the level is. One the match hasn't got may rest, with nothing of it in the world
	{
		TArray<int32> Marks;
		for (TActorIterator<ASimulatedActor> It(World, SignIs); It; ++It)
		{
			if (IsValid(*It) && *It != Signs[Door].Get() && *It != Signs[Chest].Get() && !It->IsHidden() && It->GetRootComponent() && It->GetRootComponent()->IsRegistered())
			{
				Marks.Add(Read<int32>(*It, TEXT("Mark")));
			}
		}
		return FString::JoinBy(Marks, TEXT(" "), [](int32 One) { return FString::FromInt(One); });
	};

	for (const int32 Which : { Lamp, Door, Chest }) Place(Which);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with three signs builds"));
	Goes(30);
	Check(Shows(Lamp) && Shows(Door) && Shows(Chest) && Read<int32>(Signs[Chest].Get(), TEXT("Ticks")) > 5, TEXT("...and plays"));
	TArray<uint8> Now, Old;
	FString Said;
	Check(Match->SaveCheckpoint(Old, Said), *FString::Printf(TEXT("...and is saved: %s"), *Said));
	Match->Stop();

	// The update
	Signs[Lamp]->Destroy();
	Loads[Lamp]->Destroy();
	Place(Added);
	Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("the level builds with one of them deleted and another added"));
	Goes(30);
	Check(Shows(Door) && Shows(Chest) && Shows(Added), TEXT("...and plays"));
	Check(Match->SaveCheckpoint(Now, Said), *FString::Printf(TEXT("...and is saved too: %s"), *Said));

	Check(Match->LoadCheckpoint(Old, Said), *FString::Printf(TEXT("the save from before it loads: %s"), *Said));
	Goes(10);
	const bool bDoor = Shows(Door), bChest = Shows(Chest);
	Check(bDoor && bChest, TEXT("each Actor still in the level shows what the save has of it"));
	Check(Anew() == TEXT("1"), *FString::Printf(TEXT("...the deleted one is made anew, and the added one, which the save hasn't got, is gone: %s"), *Anew()));

	// ...and back
	Check(Match->LoadCheckpoint(Now, Said), *FString::Printf(TEXT("a save of the level as it is loads after it: %s"), *Said));
	Goes(10);
	const bool bDoorStill = Shows(Door), bChestStill = Shows(Chest);
	Check(bDoorStill && bChestStill && Anew() == TEXT("4"), *FString::Printf(TEXT("...with each Actor its own still: %s"), *Anew()));
	Match->Stop();
	for (TActorIterator<ASimulatedActor> It(World, SignIs); It; ++It) It->Destroy();
	for (const int32 Which : { Door, Chest, Added })
	{
		if (Loads[Which].IsValid()) Loads[Which]->Destroy();
	}
}
