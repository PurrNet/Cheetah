#pragma once

#include "ActorFactories/ActorFactory.h"
#include "Builders/CubeBuilder.h"
#include "Components/StaticMeshComponent.h"
#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavigationSystem.h"
#include "PurrMatch.h"
#include "UObject/StrongObjectPtr.h"
#include "obstacles-doors/Doorway.h"

using EMode = ERuntimeGenerationType;

/** Ground to walk, and the NavMeshes of it as Build Paths leaves them. */
struct FHalls
{
	UWorld* World;
	TSet<AActor*> Before;
	TStrongObjectPtr<UNavigationSystemV1> System;

	// Two rooms and the one way between them, 9 m by 6, nearly as compiler/unreal/tests/obstacles-doors has them, whose first room is
	// narrower: before 5.8 Unreal has no ground for a Large agent in the others. Or a hall of 16 by 10
	explicit FHalls(UWorld* In, bool bHall = false) : FHalls(In, bHall ? TArray<FBox>{ FBox(FVector(-50, -50, -100), FVector(1650, 1050, 0)) }
		: TArray<FBox>{ FBox(FVector(-135, -35, -100), FVector(235, 635, 0)), FBox(FVector(-35, -35, -100), FVector(835, 235, 0)), FBox(FVector(565, -35, -100), FVector(835, 635, 0)) },
		FBox(FVector(-300, -300, -400), FVector(1900, 1300, 600))) {}

	// ...or floors of a test's own, and what the Nav Mesh Bounds Volume is
	FHalls(UWorld* In, const TArray<FBox>& Floors, const FBox& Bounds) : World(In)
	{
		for (TActorIterator<AActor> One(World); One; ++One) Before.Add(*One);
		for (const FBox& One : Floors) Lay(One.GetCenter(), One.GetSize());
		ANavMeshBoundsVolume* Volume = World->SpawnActor<ANavMeshBoundsVolume>(Bounds.GetCenter(), FRotator::ZeroRotator);
		UCubeBuilder* Box = NewObject<UCubeBuilder>();
		Box->X = Bounds.GetSize().X;
		Box->Y = Bounds.GetSize().Y;
		Box->Z = Bounds.GetSize().Z;
		UActorFactory::CreateBrushForVolumeActor(Volume, Box);
	}

	~FHalls()
	{
		Unlay();
		for (TActorIterator<AActor> One(World); One; ++One)
		{
			if (!Before.Contains(*One)) One->Destroy();
		}
	}

	AStaticMeshActor* Lay(const FVector& Center, const FVector& Size)
	{
		AStaticMeshActor* Made = World->SpawnActor<AStaticMeshActor>(Center, FRotator::ZeroRotator);
		UStaticMeshComponent* Its = Made->GetStaticMeshComponent();
		Its->SetMobility(EComponentMobility::Movable); // A world that plays gives a static one no mesh
		Its->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Its->SetMobility(EComponentMobility::Static);
		Made->SetActorScale3D(Size / 100);
		return Made;
	}

	static void Set(ANavigationData* Nav, EMode Mode)
	{
		FEnumProperty* Is = CastFieldChecked<FEnumProperty>(ANavigationData::StaticClass()->FindPropertyByName(TEXT("RuntimeGeneration")));
		Is->GetUnderlyingProperty()->SetIntPropertyValue(Is->ContainerPtrToValuePtr<void>(Nav), int64(Mode));
	}

	// Of the first agent, with who is there. A level the editor has open builds each mode, and a game's world only a Dynamic one,
	// which is set to the mode once it's built. The world doesn't tick, so nothing of Unreal's changes it after: the match has the
	// rest to do
	ARecastNavMesh* Paths(EMode Mode)
	{
		Unlay();
		const bool bEditor = World->WorldType == EWorldType::Editor;
		ARecastNavMesh* Makes = GetMutableDefault<ARecastNavMesh>();
		const EMode Was = Makes->GetRuntimeGenerationMode();
		Set(Makes, bEditor ? Mode : EMode::Dynamic);
		FNavigationSystem::AddNavigationSystemToWorld(*World, bEditor ? FNavigationSystemRunMode::EditorMode : FNavigationSystemRunMode::GameMode);
		System.Reset(FNavigationSystem::GetCurrent<UNavigationSystemV1>(World));
		if (System)
		{
			System->RemoveNavigationBuildLock(0xFF, UNavigationSystemV1::ELockRemovalRebuildAction::NoRebuild); // The editor's builds wait seconds for assets
			System->Build();
		}
		Set(Makes, Was);
		for (TActorIterator<ARecastNavMesh> Nav(World); Nav; ++Nav) Set(*Nav, Mode);
		return Of(TEXT("Walker"));
	}

	ARecastNavMesh* Of(FName Agent) const
	{
		for (TActorIterator<ARecastNavMesh> Nav(World); Nav; ++Nav)
		{
			if (Nav->GetConfig().Name == Agent) return *Nav;
		}
		return nullptr;
	}

	// How much ground each agent has, once what's being built is
	bool Ground(FString& Said) const
	{
		bool bAll = true;
		for (const TCHAR* Agent : { TEXT("Walker"), TEXT("Large") })
		{
			ARecastNavMesh* Nav = Of(Agent);
			FRecastDebugGeometry Has;
			if (Nav)
			{
				Nav->EnsureBuildCompletion();
				Nav->GetDebugGeometryForTile(Has, FNavTileRef());
			}
			Said += FString::Printf(TEXT(", %s %d"), Agent, Has.MeshVerts.Num());
			bAll = bAll && Has.MeshVerts.Num() > 0;
		}
		return bAll;
	}

	void Unlay()
	{
		if (System)
		{
			System->CleanUp(FNavigationSystem::ECleanupMode::CleanupWithWorld);
			World->SetNavigationSystem(nullptr);
		}
		System.Reset();
		for (TActorIterator<ARecastNavMesh> Nav(World); Nav; ++Nav)
		{
			if (!Before.Contains(*Nav)) Nav->Destroy();
		}
	}
};

template <typename T> T* Put(UWorld* World, const FVector& At)
{
	FActorSpawnParameters Always;
	Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<T>(At, FRotator::ZeroRotator, Always);
}

// A component as the level's Details add one: only what's told of it is another than Unreal has it
template <typename T> T* Has(AActor* On, const FTransform& At, TFunctionRef<void(T&)> Details)
{
	T* Made = NewObject<T>(On, NAME_None, RF_Transactional);
	On->AddInstanceComponent(Made);
	if (USceneComponent* Its = Cast<USceneComponent>(Made))
	{
		Its->SetMobility(EComponentMobility::Movable);
		Its->SetupAttachment(On->GetRootComponent());
		Its->SetRelativeTransform(At);
	}
	Details(*Made);
	Made->RegisterComponent();
	return Made;
}
template <typename T> T* Has(AActor* On, TFunctionRef<void(T&)> Details)
{
	return Has<T>(On, FTransform::Identity, Details);
}

inline ALump* Lump(UWorld* World, const FVector& At, const FRotator& Turn = FRotator::ZeroRotator, const FVector& Scale = FVector::OneVector)
{
	ALump* Made = Put<ALump>(World, At);
	USceneComponent* Root = NewObject<USceneComponent>(Made, TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	Made->SetRootComponent(Root);
	Root->RegisterComponent();
	Made->SetActorTransform(FTransform(Turn, At, Scale));
	return Made;
}

inline void Blocks(UPrimitiveComponent& One, const TCHAR* Profile = TEXT("BlockAllDynamic"))
{
	One.SetCollisionProfileName(Profile);
}

inline void Until(UPurrMatch* Match, int32 Ticks)
{
	for (int32 Frame = 0; Frame < Ticks * 4 && Match->GetTick() < Ticks; Frame++)
	{
		Match->Advance(1 / 60.0f);
	}
}

inline void Gone(UWorld* World)
{
	for (TActorIterator<ASimulatedActor> One(World); One; ++One) One->Destroy();
}

inline bool Edits(const UObject* Of, const TCHAR* Name)
{
	const FProperty* Property = Of->GetClass()->FindPropertyByName(Name);
	check(Property);
	const TGuardValue<TEnumAsByte<EWorldType::Type>> Plays(Of->GetWorld()->WorldType, EWorldType::PIE); // Details asks in Play alone
	return Of->CanEditChange(Property);
}
