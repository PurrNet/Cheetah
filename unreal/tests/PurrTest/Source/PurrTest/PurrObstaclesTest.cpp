// What cuts the NavMesh as the match goes: every kind of it held to Unreal's own Dynamic NavMesh, a door that opens and shuts
// on one whose way leads through it, a pallet one goes round, code that changes what cuts, nodes, and what does nothing

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "ActorFactories/ActorFactory.h"
#include "Builders/CubeBuilder.h"
#include "EngineUtils.h"
#include "NavAreas/NavArea_Null.h"
#include "NavAreas/NavArea_Obstacle.h"
#include "NavAreas/NavAreaMeta_SwitchByAgent.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavModifierComponent.h"
#include "NavigationSystem.h"
#include "PhysicsEngine/BodySetup.h"
#include "PurrBuild.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrNodes.h"
#include "PurrTestCheck.h"
#include "UObject/StrongObjectPtr.h"
#include "obstacles-code/Parcel.h"
#include "obstacles-doors/Doorway.h"
#include "obstacles/Barrier.h"

namespace
{
	using EMode = ERuntimeGenerationType;

	// Ground to walk, and the NavMeshes of it as Build Paths leaves them
	struct FHalls
	{
		UWorld* World;
		TSet<AActor*> Before;
		TStrongObjectPtr<UNavigationSystemV1> System;

		// Two rooms and the one way between them, 9 m by 6, nearly as compiler/unreal/tests/obstacles-doors has them. Or a hall of 16 by 10
		explicit FHalls(UWorld* In, bool bHall = false) : World(In)
		{
			for (TActorIterator<AActor> One(World); One; ++One) Before.Add(*One);
			if (bHall)
			{
				Lay(FVector(800, 500, -50), FVector(1700, 1100, 100));
			}
			else
			{
				Lay(FVector(50, 300, -50), FVector(370, 670, 100)); // Wider, for a Large one: before 5.8 Unreal has no ground for it in the others
				Lay(FVector(400, 100, -50), FVector(870, 270, 100));
				Lay(FVector(700, 300, -50), FVector(270, 670, 100));
			}
			ANavMeshBoundsVolume* Bounds = World->SpawnActor<ANavMeshBoundsVolume>(FVector(800, 500, 100), FRotator::ZeroRotator);
			UCubeBuilder* Box = NewObject<UCubeBuilder>();
			Box->X = 2200;
			Box->Y = 1600;
			Box->Z = 1000;
			UActorFactory::CreateBrushForVolumeActor(Bounds, Box);
		}

		~FHalls()
		{
			Unlay();
			for (TActorIterator<AActor> One(World); One; ++One)
			{
				if (!Before.Contains(*One)) One->Destroy();
			}
		}

		void Lay(const FVector& Center, const FVector& Size)
		{
			AStaticMeshActor* Made = World->SpawnActor<AStaticMeshActor>(Center, FRotator::ZeroRotator);
			UStaticMeshComponent* Its = Made->GetStaticMeshComponent();
			Its->SetMobility(EComponentMobility::Movable); // A world that plays gives a static one no mesh
			Its->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Its->SetMobility(EComponentMobility::Static);
			Made->SetActorScale3D(Size / 100);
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

	// 0 for no ground, 1 for dear ground and 2 for the rest, as ADowser has it
	int32 GroundAt(const ARecastNavMesh* Nav, const FVector& At)
	{
		FNavLocation On;
		if (!Nav || !Nav->ProjectPoint(At, On, FVector(5, 5, 60))) return 0;
		return Nav->GetAreaClass(Nav->GetPolyAreaID(On.NodeRef)) == UNavArea_Obstacle::StaticClass() ? 1 : 2;
	}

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

	ALump* Lump(UWorld* World, const FVector& At, const FRotator& Turn = FRotator::ZeroRotator, const FVector& Scale = FVector::OneVector)
	{
		ALump* Made = Put<ALump>(World, At);
		USceneComponent* Root = NewObject<USceneComponent>(Made, TEXT("Root"));
		Root->SetMobility(EComponentMobility::Movable);
		Made->SetRootComponent(Root);
		Root->RegisterComponent();
		Made->SetActorTransform(FTransform(Turn, At, Scale));
		return Made;
	}

	void Blocks(UPrimitiveComponent& One, const TCHAR* Profile = TEXT("BlockAllDynamic"))
	{
		One.SetCollisionProfileName(Profile);
	}

	void Until(UPurrMatch* Match, int32 Ticks)
	{
		for (int32 Frame = 0; Frame < Ticks * 4 && Match->GetTick() < Ticks; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
	}

	// One of each kind in a hall, far enough from the others. bSolid: with what's only solid
	void Field(UWorld* World, bool bSolid)
	{
		const TSubclassOf<UNavArea> Hole = UNavArea_Null::StaticClass(), Dear = UNavArea_Obstacle::StaticClass();
		Has<UBoxComponent>(Lump(World, FVector(200, 200, 0), FRotator(0, 30, 0), FVector(1.5, 1, 1)), FTransform(FVector(20, 10, 0)), [&](UBoxComponent& Is) { Is.SetBoxExtent(FVector(60, 20, 50)); Is.bDynamicObstacle = true; Is.SetAreaClassOverride(Hole); });
		Has<USphereComponent>(Lump(World, FVector(500, 200, 0)), FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(1.2)), [&](USphereComponent& Is) { Is.SetSphereRadius(50); Is.bDynamicObstacle = true; Is.SetAreaClassOverride(Hole); });
		Has<UCapsuleComponent>(Lump(World, FVector(800, 200, 0)), [](UCapsuleComponent& Is) { Is.SetCapsuleSize(60, 90); Is.bDynamicObstacle = true; });
		Has<UBoxComponent>(Lump(World, FVector(1100, 200, 0), FRotator(25, 40, 10)), [&](UBoxComponent& Is) { Is.SetBoxExtent(FVector(80, 50, 40)); Is.bDynamicObstacle = true; Is.SetAreaClassOverride(Dear); });

		ALump* Cart = Lump(World, FVector(1400, 200, 0), FRotator(0, -20, 0));
		Has<USphereComponent>(Cart, FTransform(FVector(-50, 0, 0)), [](USphereComponent& Is) { Is.SetSphereRadius(30); Blocks(Is); });
		Has<UBoxComponent>(Cart, FTransform(FRotator(0, 45, 0), FVector(50, 0, 0)), [](UBoxComponent& Is) { Is.SetBoxExtent(FVector(20, 50, 40)); Blocks(Is); });
		Has<UNavModifierComponent>(Cart, [](UNavModifierComponent&) {});
		Has<UNavModifierComponent>(Lump(World, FVector(200, 500, 0), FRotator(0, 45, 0), FVector(2)), [&](UNavModifierComponent& Is) { Is.FailsafeExtent = FVector(80, 40, 50); Is.SetAreaClass(Dear); });

		Has<UBoxComponent>(Lump(World, FVector(500, 500, 0)), [&](UBoxComponent& Is) { Is.SetBoxExtent(FVector(50, 50, 50)); Is.bDynamicObstacle = true; Is.SetAreaClassOverride(Hole); Is.SetCanEverAffectNavigation(false); });
		Has<UStaticMeshComponent>(Lump(World, FVector(800, 500, 0)), FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(1.4, 1, 1)), [](UStaticMeshComponent& Is)
		{
			Is.SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Is.bOverrideNavigationExport = Is.bForceNavigationObstacle = true;
			Blocks(Is);
		});
		ALump* Both = Lump(World, FVector(1100, 500, 0)); // A hole in dear ground
		Has<USphereComponent>(Both, [](USphereComponent& Is) { Is.SetSphereRadius(110); Is.bDynamicObstacle = true; });
		Has<UBoxComponent>(Both, [&](UBoxComponent& Is) { Is.SetBoxExtent(FVector(20, 20, 50)); Is.bDynamicObstacle = true; Is.SetAreaClassOverride(Hole); });

		// Over the ground, too low for who walks there: only a Nav Modifier reaches down
		Has<UBoxComponent>(Lump(World, FVector(1400, 500, 0)), FTransform(FVector(0, 0, 180)), [&](UBoxComponent& Is) { Is.SetBoxExtent(FVector(50, 50, 60)); Is.bDynamicObstacle = true; Is.SetAreaClassOverride(Hole); });
		Has<UNavModifierComponent>(Lump(World, FVector(200, 800, 180)), [](UNavModifierComponent& Is) { Is.FailsafeExtent = FVector(50, 50, 60); });
		Has<UNavModifierComponent>(Lump(World, FVector(500, 800, 180)), [](UNavModifierComponent& Is) { Is.FailsafeExtent = FVector(50, 50, 60); Is.bIncludeAgentHeight = false; });

		if (bSolid)
		{
			Has<UBoxComponent>(Lump(World, FVector(800, 800, 0)), [](UBoxComponent& Is) { Is.SetBoxExtent(FVector(50, 50, 80)); Blocks(Is); });
			Has<UBoxComponent>(Lump(World, FVector(1100, 800, 0)), [](UBoxComponent& Is) { Is.SetBoxExtent(FVector(50, 50, 12)); Blocks(Is); }); // One steps on it
			Has<USphereComponent>(Lump(World, FVector(1400, 800, 40)), [](USphereComponent& Is) { Is.SetSphereRadius(60); Blocks(Is); });
			Has<UBoxComponent>(Lump(World, FVector(1100, 950, 0)), [](UBoxComponent& Is) { Is.SetBoxExtent(FVector(30, 30, 80)); Blocks(Is, TEXT("OverlapAllDynamic")); }); // Which stops nobody
		}
	}

	void Gone(UWorld* World)
	{
		for (TActorIterator<ASimulatedActor> One(World); One; ++One) One->Destroy();
	}

	// The match's ground, cut by those that stand on it, held to what Unreal builds with them there
	void Kinds(UPurrMatch* Match, UWorld* World, EMode Mode, const TCHAR* What)
	{
		constexpr int32 Across = 161, Down = 101;
		FHalls Hall(World, true);
		Field(World, Mode == EMode::Dynamic);
		TArray<int32> Unreals;
		{
			const ARecastNavMesh* Nav = Hall.Paths(Mode);
			for (int32 i = 0; i < Across * Down; i++) Unreals.Add(GroundAt(Nav, FVector(i % Across * 10, i / Across * 10, 0)));
		}
		Gone(World);
		const ARecastNavMesh* Plain = Hall.Paths(Mode);
		Check(GroundAt(Plain, FVector(200, 200, 0)) == 2, TEXT("a hall with nobody in it has ground all over"));
		Field(World, true);
		ADowser* Feels = Put<ADowser>(World, FVector::ZeroVector);
		Feels->Across = Across;
		Feels->Down = Down;
		Check(FPurrBuild::Build(World) && Match->Start(FString()), *FString::Printf(TEXT("a level with one of each kind builds: %s"), What));
		Until(Match, Down + 25);
		const TArray<int32> Its = Feels->Found;
		Match->Stop();
		Gone(World);

		// An edge may be off by what Unreal's cells are, 19 cm, and by how straight it draws it
		const auto Same = [&Unreals](int32 X, int32 Y)
		{
			const int32 Is = Unreals[Y * Across + X];
			for (int32 i = FMath::Max(Y - 3, 0); i <= FMath::Min(Y + 3, Down - 1); i++)
			{
				for (int32 k = FMath::Max(X - 3, 0); k <= FMath::Min(X + 3, Across - 1); k++)
				{
					if (Unreals[i * Across + k] != Is) return false;
				}
			}
			return true;
		};
		int32 Held[3] = {}, Off = 0;
		FVector First = FVector::ZeroVector;
		for (int32 i = 0; i < Unreals.Num() && Its.Num() == Unreals.Num(); i++)
		{
			if (Same(i % Across, i / Across))
			{
				Held[Unreals[i]]++;
				First = Off || Its[i] == Unreals[i] ? First : FVector(i % Across * 10, i / Across * 10, 0);
				Off += Its[i] != Unreals[i];
			}
		}
		const bool bGood = Its.Num() == Unreals.Num() && !Off && Held[0] > 200 && Held[1] > 200 && Held[2] > 5000;
		Check(bGood, *FString::Printf(TEXT("%s, the match's ground is cut where Unreal's is: %d of %d points off, of %d in holes and %d on dear ground, the first at %s"), What, Off, Its.Num(), Held[0], Held[1], *First.ToCompactString()));
		for (int32 Row = 0; Row < Down && !bGood; Row += 2)
		{
			FString Line[2];
			for (int32 i = 0; i < Across; i += 2)
			{
				for (int32 k = 0; k < 2; k++)
				{
					const TArray<int32>& Of = k ? Its : Unreals;
					Line[k] += Of.IsValidIndex(Row * Across + i) ? TEXT("#o.")[Of[Row * Across + i]] : TEXT('?');
				}
			}
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s   %s"), *Line[0], *Line[1]); // Unreal's, and the match's
		}
	}

	void Doors(UPurrMatch* Match, UWorld* World)
	{
		FHalls Rooms(World);
		Rooms.Paths(EMode::DynamicModifiersOnly); // Before they're there, as Build Paths leaves them out (LeftOut)
		ADoorway* Door = Put<ADoorway>(World, FVector(400, 100, 0));
		Door->Turns = { 60, 100, 240 };
		APallet* Load = Put<APallet>(World, FVector(700, 350, 40));
		AVisitor* Guest = Put<AVisitor>(World, FVector(100, 500, 73));
		Guest->Lane = 1;
		Guest->Goal = FVector(720, 200, 0);
		AVisitor* Other = Put<AVisitor>(World, FVector(700, 580, 73));
		Other->Lane = 2;
		Other->Goal = FVector(700, 100, 0);
		Other->Load = Load;
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with a door that's a Dynamic Obstacle builds"));
		Until(Match, 50);
		Check(Guest->Went == 0 && Guest->Farthest < 110, *FString::Printf(TEXT("nobody sets off while the door is shut: at %s, gone %d times"), *Guest->GetActorLocation().ToCompactString(), Guest->Went));
		Until(Match, 230);
		Check(Guest->Went == 1 && !Guest->CameAt && Guest->Farthest > 300 && Guest->Farthest < 360, *FString::Printf(TEXT("it opens and one goes, it shuts and they stop at it: %.0f cm along"), Guest->Farthest));
		Until(Match, 330);
		Check(Guest->Went == 2 && Guest->CameAt > 240, *FString::Printf(TEXT("it opens again and they're through, in tick %d"), Guest->CameAt));
		Check(Other->CameAt > 0 && Other->Nearest > 58, *FString::Printf(TEXT("another goes round a pallet with a Nav Modifier, %.0f cm from its middle, and is there in tick %d"), Other->Nearest, Other->CameAt));
		Check(FMath::IsNearlyEqual(Door->Leaf->GetRelativeLocation().Z, 400, 1), TEXT("and this machine sees the door up"));
		Match->Stop();
		Gone(World);
	}

	bool Edits(const UObject* Of, const TCHAR* Name)
	{
		const FProperty* Property = Of->GetClass()->FindPropertyByName(Name);
		check(Property);
		const TGuardValue<TEnumAsByte<EWorldType::Type>> Plays(Of->GetWorld()->WorldType, EWorldType::PIE); // Details asks in Play alone
		return Of->CanEditChange(Property);
	}

	// Every line simulated code may change it by, each asked for a way (obstacles/expected.log), and what this machine shows of it
	void Coded(UPurrMatch* Match, UWorld* World)
	{
		FHalls Rooms(World);
		Rooms.Paths(EMode::DynamicModifiersOnly);
		FString Had;
		const bool bHad = Rooms.Ground(Had);
		Check(bHad, *FString::Printf(TEXT("each agent has ground in the rooms, in corners%s"), *Had));
		FHalls::Set(Rooms.Of(TEXT("Large")), EMode::Dynamic);
		ATarPit* Pit = Put<ATarPit>(World, FVector(700, 300, 0));
		Pit->Pool->SetSphereRadius(110);
		ABarrier* Door = Put<ABarrier>(World, FVector(400, 100, 0));
		Door->Pit = Pit;
		Door->Kinds = { UNavArea_Null::StaticClass(), UNavArea_Obstacle::StaticClass() };
		Door->Slab->SetupAttachment(Door->GetRootComponent());
		Door->Slab->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Door->Slab->SetRelativeTransform(FTransform(FRotator::ZeroRotator, FVector(-300, 200, 0), FVector(2.4, 0.4, 2)));
		Door->Slab->SetMobility(EComponentMobility::Movable);
		Blocks(*Door->Slab);
		Had.Reset();
		const bool bHas = Rooms.Ground(Had);
		Check(bHas, *FString::Printf(TEXT("and with a door and a slab in them%s"), *Had));
		Check(FPurrBuild::Build(World), TEXT("a level whose code changes what cuts the ground builds"));
		FListens Listens;
		Check(Match->Start(FString()), TEXT("...and plays"));
		const auto Now = [Door, Pit](bool bDoor, UClass* Of, bool bAffects, UClass* Tar, bool bRelevant)
		{
			const UBoxComponent* Leaf = Door->Leaf;
			return bool(Leaf->bDynamicObstacle) == bDoor && Leaf->GetDesiredAreaClass() == Of && Leaf->CanEverAffectNavigation() == bAffects && Pit->Tar->AreaClass == Tar && Pit->Tar->IsNavigationRelevant() == bRelevant;
		};
		UClass *const Hole = UNavArea_Null::StaticClass(), *const Dear = UNavArea_Obstacle::StaticClass();
		FString Wrong;
		const auto At = [&](int32 Tick, bool bRight) { if (!bRight) Wrong += FString::Printf(TEXT(" %d"), Tick); };
		const struct { int32 Tick; bool bDoor; UClass* Of; bool bAffects; UClass* Tar; bool bRelevant; } Seen[] = {
			{ 5, false, Hole, true, Dear, true }, { 8, true, Dear, true, Dear, true }, { 11, true, Hole, true, Dear, true }, { 14, true, Hole, false, Dear, true }, { 17, true, Hole, true, Dear, true },
			{ 29, true, Hole, true, Hole, true }, { 32, true, Hole, true, Hole, false }, { 35, true, Hole, true, Dear, true }, { 38, true, Hole, true, Hole, true }, { 44, true, Hole, true, nullptr, true } };
		for (const auto& One : Seen)
		{
			Until(Match, One.Tick);
			At(One.Tick, Door->Steps == One.Tick && Now(One.bDoor, One.Of, One.bAffects, One.Tar, One.bRelevant));
		}
		Check(Wrong.IsEmpty(), *FString::Printf(TEXT("this machine's components have what the match's do, and not in ticks%s"), Wrong.IsEmpty() ? TEXT(": none") : *Wrong));
		Check(Pit->Tar->FailsafeExtent == FVector(20) && !Pit->Tar->bIncludeAgentHeight, *FString::Printf(TEXT("with a Nav Modifier's own box: %s"), *Pit->Tar->FailsafeExtent.ToString()));
		Check(!Edits(Door->Leaf, TEXT("bDynamicObstacle")) && !Edits(Door->Leaf, TEXT("bCanEverAffectNavigation")) && !Edits(Pit->Tar, TEXT("AreaClass")) && !Edits(Pit->Tar, TEXT("FailsafeExtent")), TEXT("Details in Play greys what only the match changes"));
		Until(Match, 72);
		Check(!Door->Slab->CanEverAffectNavigation(), TEXT("and one that's solid is no more of the NavMesh's here"));
		Match->Stop();
		Check(Edits(Door->Leaf, TEXT("bDynamicObstacle")) && Edits(Pit->Tar, TEXT("AreaClass")), TEXT("...and once it's over they're the level's again"));

		// The rig's rooms have the same ways, a few centimeters longer or shorter
		TArray<FString> Lines, Ways;
		Listens.Said.ParseIntoArrayLines(Lines);
		for (const FString& Line : Lines)
		{
			int32 From = Line.Find(TEXT(" over "));
			if (From != INDEX_NONE && (Line.Contains(TEXT(": there")) || Line.Contains(TEXT(": no way")))) Ways.Add(Line.Left(From));
		}
		const TCHAR* const Should[] = { TEXT("shut: no way"), TEXT("open: there"), TEXT("dear: there"), TEXT("closed: no way"), TEXT("not its business: there"), TEXT("moved off: there"), TEXT("narrow: there"), TEXT("wide again: no way"),
			TEXT("beside dear tar: there"), TEXT("beside a hole: no way"), TEXT("beside nothing: there"), TEXT("dear once more: there"), TEXT("round its pool still: no way"), TEXT("a small pool: there"), TEXT("a slab in the large one's way: no way"),
			TEXT("let through: there"), TEXT("asked for alone: no way"), TEXT("all of it off: there"), TEXT("on again: no way"), TEXT("a vehicle stops there: no way"), TEXT("nobody does: there"), TEXT("all do: no way"), TEXT("which is nobody's business: there") };
		int32 Right = 0;
		while (Right < int32(UE_ARRAY_COUNT(Should)) && Ways.IsValidIndex(Right) && Ways[Right].EndsWith(Should[Right])) Right++;
		Check(Right == int32(UE_ARRAY_COUNT(Should)) && Ways.Num() == Right, *FString::Printf(TEXT("and each line of code has the ways it should: %d of %d%s"), Right, int32(UE_ARRAY_COUNT(Should)), Ways.IsValidIndex(Right) ? *(TEXT(", and then ") + Ways[Right]) : TEXT("")));
		Gone(World);
	}

	// A Blueprint's Nav Modifier, changed by its graph, and an obstacle a graph gives its Actor
	void Drawn(UPurrMatch* Match, UWorld* World)
	{
		const TGuardValue<FString> Source(FPurrBuild::OtherSource, FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("NoSource"))); // Which isn't there: no C++ of the project's
		FHalls Rooms(World);
		Rooms.Paths(EMode::DynamicModifiersOnly);
		FFlowDrawing On(TEXT("BP_Gate"), ASimulatedActor::StaticClass());
		USimpleConstructionScript* Parts = On.Blueprint->SimpleConstructionScript;
		USCS_Node* Bar = Parts->CreateNode(UNavModifierComponent::StaticClass(), TEXT("Bar"));
		CastChecked<UNavModifierComponent>(Bar->ComponentTemplate)->FailsafeExtent = FVector(20, 120, 100);
		Parts->AddNode(Bar);
		const FEdGraphPinType Area = FDrawing::Type(S::PC_Class, UNavArea::StaticClass());
		On.Variable(TEXT("Way"), FDrawing::Type(S::PC_Byte, StaticEnum<EPathStatus>()));
		On.Variable(TEXT("Is"), Area);
		On.Variable(TEXT("Next"), Area);
		On.Variable(TEXT("Shape"), FDrawing::Type(S::PC_Struct, FMatchNavObstacle::StaticStruct()));
		On.Variable(TEXT("Ticks"), FDrawing::Type(S::PC_Int));
		UClass* Made = On.Compile();
		CastFieldChecked<FClassProperty>(Made->FindPropertyByName(TEXT("Next")))->SetObjectPropertyValue_InContainer(Made->GetDefaultObject(), UNavArea_Obstacle::StaticClass());

		UClass *const Modifier = UNavModifierComponent::StaticClass(), *const Nodes = UPurrMatchNodes::StaticClass();
		const auto Its = [&On](UEdGraphNode* Node) { On.Wire(On.Get(TEXT("Bar")), TEXT("Bar"), Node, TEXT("self")); return Node; };
		const auto Relevant = [&](const TCHAR* Is) { On.Say(On.Do(Its(On.Call(UNavRelevantComponent::StaticClass(), TEXT("SetNavigationRelevancy")))), TEXT("bRelevant"), Is); };
		On.From(On.Event(TEXT("SimulatedTick")));
		On.Grow(TEXT("Ticks"));
		UEdGraphNode* Asks = On.Do(On.Call(Nodes, TEXT("MatchNavigationFindPath")));
		On.Say(Asks, TEXT("From"), TEXT("100, 500, 0"));
		On.Say(Asks, TEXT("To"), TEXT("700, 200, 0"));
		On.Keep(TEXT("Way"), Asks);
		UEdGraphNode* Which = On.Add<UK2Node_VariableGet>([Modifier](UK2Node_VariableGet* Node) { Node->VariableReference.SetExternalMember(TEXT("AreaClass"), Modifier); });
		On.Wire(Its(Which), TEXT("AreaClass"), On.Do(On.Set(TEXT("Is"))), TEXT("Is"));
		const auto When = [&](int32 Tick, TFunctionRef<void()> Then)
		{
			UEdGraphNode* If = On.When(TEXT("Ticks"), Tick);
			Then();
			On.From(If, TEXT("else"));
		};
		When(20, [&]
		{
			UEdGraphNode* Sets = On.Do(On.Call(Modifier, TEXT("SetAreaClass"))); // By its class, and to a variable's
			UEdGraphNode* Found = On.Call(AActor::StaticClass(), TEXT("GetComponentByClass"));
			On.Choose(Found, TEXT("ComponentClass"), Modifier);
			On.Wire(Found, TEXT("ReturnValue"), Sets, TEXT("self"));
			On.Wire(On.Get(TEXT("Next")), TEXT("Next"), Sets, TEXT("NewAreaClass"));
		});
		When(40, [&] { On.Choose(On.Do(Its(On.Call(Modifier, TEXT("SetAreaClass")))), TEXT("NewAreaClass"), UNavArea_Null::StaticClass()); Relevant(TEXT("false")); });
		When(60, [&] { Relevant(TEXT("true")); });
		When(80, [&]
		{
			Relevant(TEXT("false"));
			On.Wire(On.Get(TEXT("Shape")), TEXT("Shape"), On.Do(On.Call(Nodes, TEXT("MatchNavigationSetObstacle"))), TEXT("Obstacle"));
		});
		When(100, [&] { On.Do(On.Call(Nodes, TEXT("MatchNavigationRemoveObstacle"))); });
		Made = On.Compile();
		CastFieldChecked<FStructProperty>(Made->FindPropertyByName(TEXT("Shape")))->ContainerPtrToValuePtr<FMatchNavObstacle>(Made->GetDefaultObject())->BoxExtent = FVector(20, 120, 100);
		ASimulatedActor* Gate = World->SpawnActor<ASimulatedActor>(Made, FVector(400, 100, 0), FRotator::ZeroRotator);
		const auto Says = [&On]
		{
			for (const UEdGraphNode* Node : On.Graph->Nodes)
			{
				if (Node->bHasCompilerMessage) UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %s"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Node->ErrorMsg);
			}
		};
		const bool bBuilt = FPurrBuild::Build(World);
		Says();
		Check(bBuilt && Match->Start(FString()), TEXT("a graph that changes a Nav Modifier builds"));
		const auto Is = [&](int32 Tick, bool bWay, UClass* Of, const TCHAR* What)
		{
			Until(Match, Tick);
			const EPathStatus Way = EPathStatus(Read<uint8>(Gate, TEXT("Way")));
			UClass *const Now = Cast<UClass>(CastFieldChecked<FClassProperty>(Gate->GetClass()->FindPropertyByName(TEXT("Is")))->GetObjectPropertyValue_InContainer(Gate)), *const Here = Gate->FindComponentByClass<UNavModifierComponent>()->AreaClass;
			Check((Way == EPathStatus::Complete) == bWay && Now == Of && Here == Of, *FString::Printf(TEXT("%s: %s, with the Area Class %s, and here %s"), What, Way == EPathStatus::Complete ? TEXT("there's a way") : TEXT("no way"), *GetNameSafe(Now), *GetNameSafe(Here)));
		};
		UClass *const Hole = UNavArea_Null::StaticClass(), *const Dear = UNavArea_Obstacle::StaticClass();
		Is(18, false, Hole, TEXT("a Blueprint's Nav Modifier shuts the way"));
		Is(38, true, Dear, TEXT("Set Area Class makes it dear"));
		Is(58, true, Hole, TEXT("Set Navigation Relevancy turns it off"));
		Is(78, false, Hole, TEXT("...and on"));
		Is(98, false, Hole, TEXT("Match Navigation Set Obstacle shuts it too"));
		Is(118, true, Hole, TEXT("until Match Navigation Remove Obstacle"));
		Match->Stop();

		// What does nothing is said on its node
		On.From(On.EventTick());
		UEdGraphNode* Here = On.Do(Its(On.Call(Modifier, TEXT("SetAreaClass"))));
		On.Compile();
		Check(!FPurrBuild::Build(World) && Here->bHasCompilerMessage && Here->ErrorMsg.Contains(TEXT("is the match's")), *FString::Printf(TEXT("Event Tick can't change it: %s"), *Here->ErrorMsg));
		On.Graph->RemoveNode(Here);
		On.From(On.Event(TEXT("OnSpawned")));
		UEdGraphNode* Other = On.Do(Its(On.Call(Modifier, TEXT("SetAreaClassToReplace"))));
		On.Compile();
		Check(!FPurrBuild::Build(World) && Other->bHasCompilerMessage && Other->ErrorMsg.Contains(TEXT("has no Area Class to Replace")), *FString::Printf(TEXT("and Set Area Class to Replace isn't the match's: %s"), *Other->ErrorMsg));
		Gone(World);
	}

	// Build Paths, in a level the editor has open: what the match cuts itself leaves no hole of its own behind
	void LeftOut()
	{
		UWorld* Level = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Halls"), CreatePackage(TEXT("/Temp/PurrHalls")));
		{
			FHalls Rooms(Level);
			Put<ADoorway>(Level, FVector(400, 100, 0));
			Put<APallet>(Level, FVector(700, 350, 40));
			Put<AVisitor>(Level, FVector(700, 580, 73));
			Has<UBoxComponent>(Lump(Level, FVector(100, 350, 0)), [](UBoxComponent& Is) { Is.SetBoxExtent(FVector(40, 40, 80)); Blocks(Is); });
			const auto Under = [](const ARecastNavMesh* Nav) // Under each of them
			{
				FString Out;
				for (const FVector& At : { FVector(400, 100, 0), FVector(700, 350, 0), FVector(700, 580, 0), FVector(100, 350, 0) }) Out += GroundAt(Nav, At) ? TEXT("1") : TEXT("0");
				return Out;
			};
			FString Is = Under(Rooms.Paths(EMode::Dynamic));
			Check(Is == TEXT("1111"), *FString::Printf(TEXT("a Dynamic NavMesh is built with ground under a door, a pallet, who walks and a crate: %s"), *Is));
			Is = Under(Rooms.Paths(EMode::Static));
			Check(Is == TEXT("0010"), *FString::Printf(TEXT("a Static one with their holes, as nothing cuts it later: %s"), *Is));
			ARecastNavMesh* Nav = Rooms.Paths(EMode::DynamicModifiersOnly);
			Is = Under(Nav);
			Check(Is == TEXT("1110"), *FString::Printf(TEXT("and one with Dynamic Modifiers Only with the crate's alone, which no modifier cuts: %s"), *Is));

			// Another choice in Details counts for the next Build Paths, though none of them changed
			FProperty* Mode = ANavigationData::StaticClass()->FindPropertyByName(TEXT("RuntimeGeneration"));
			Nav->PreEditChange(Mode);
			FHalls::Set(Nav, EMode::Dynamic);
			FHalls::Set(Rooms.Of(TEXT("Large")), EMode::Dynamic);
			FPropertyChangedEvent Event(Mode, EPropertyChangeType::ValueSet);
			Nav->PostEditChangeProperty(Event);
			if (Rooms.System) Rooms.System->Build();
			Is = Under(Rooms.Of(TEXT("Walker")));
			Check(Is == TEXT("1111"), *FString::Printf(TEXT("set to Dynamic in its Details, and built again: %s"), *Is));
		}
		Level->DestroyWorld(false);
	}

	// What would do nothing, or shut someone in, is said by its name with what to do
	void Said(UWorld* World)
	{
		FHalls Rooms(World);
		const auto Text = [World](const TArray<FString>& Also = {})
		{
			TArray<FString> Fields = { TEXT("navigation"), TEXT("obstacles") };
			Fields.Append(Also);
			return FPurrBuild::LevelText(World, Fields);
		};
		const auto All = [](const FPurrLevelText& Of) { FString Out; for (const FPurrSaid& One : Of.Errors) Out += One.Text + TEXT(" "); return Out; };
		const auto Says = [&](const TCHAR* What, bool bStops = false, const TArray<FString>& Also = {})
		{
			const FPurrLevelText Is = Text(Also);
			Check(Is.bGood != bStops && All(Is).Contains(What), *FString::Printf(TEXT("it says \"%s\": %s"), What, *All(Is).Left(500)));
			Gone(World);
		};
		const auto Quiet = [&](const TCHAR* What)
		{
			const FPurrLevelText Is = Text();
			Check(Is.bGood && Is.Errors.IsEmpty(), *FString::Printf(TEXT("it has nothing to say of %s: %s"), What, *All(Is).Left(500)));
			Gone(World);
		};
		const auto Blocked = [World](TSubclassOf<UNavArea> Area, const FVector& At)
		{
			AVisitor* One = Put<AVisitor>(World, FVector(100, 500, 73));
			One->SetActorLabel(TEXT("Guard"));
			::Has<UBoxComponent>(One, FTransform(At), [Area](UBoxComponent& Is) { Is.SetBoxExtent(FVector(40)); Is.bDynamicObstacle = true; if (Area) Is.SetAreaClassOverride(Area); });
		};

		Rooms.Paths(EMode::DynamicModifiersOnly);
		Blocked(UNavArea_Null::StaticClass(), FVector::ZeroVector);
		Says(TEXT("Guard has a Purr Path Following, and its BoxComponent"), true);
		Blocked(nullptr, FVector::ZeroVector);
		Quiet(TEXT("one that carries dear ground with it"));
		Blocked(UNavArea_Null::StaticClass(), FVector(200, 0, 0));
		Quiet(TEXT("one with a hole beside it"));

		const auto Modified = [&](TFunctionRef<void(UNavModifierComponent&)> Details)
		{
			ALump* One = Lump(World, FVector(700, 300, 0));
			One->SetActorLabel(TEXT("Crate"));
			::Has<UNavModifierComponent>(One, Details);
			return One;
		};
		Modified([](UNavModifierComponent& Is) { Is.SetAreaClassToReplace(UNavArea_Obstacle::StaticClass()); });
		Says(TEXT("has Area Class to Replace set"));
		Modified([](UNavModifierComponent& Is) { Is.NavMeshResolution = ENavigationDataResolution::Low; });
		Says(TEXT("has a Nav Mesh Resolution, which does nothing in the match"));
		const auto Solid = [](AActor* On, const FVector& Half) { ::Has<UBoxComponent>(On, [&Half](UBoxComponent& Is) { Is.SetBoxExtent(Half); Blocks(Is); }); };
		Solid(Modified([](UNavModifierComponent& Is) { Is.SetAreaClass(UNavArea_Obstacle::StaticClass()); }), FVector(40));
		Says(TEXT("is solid, so Build Paths leaves a hole where it stands"));
		UNavAreaMeta_SwitchByAgent* Meta = GetMutableDefault<UNavAreaMeta_SwitchByAgent>();
		const TSubclassOf<UNavArea> Was[] = { Meta->Agent0Area, Meta->Agent1Area };
		Meta->Agent0Area = UNavArea_Obstacle::StaticClass();
		Meta->Agent1Area = UNavArea_Null::StaticClass();
		Modified([](UNavModifierComponent& Is) { Is.SetAreaClass(UNavAreaMeta_SwitchByAgent::StaticClass()); });
		Says(TEXT("which is another for each agent"));
		Meta->Agent0Area = Was[0];
		Meta->Agent1Area = Was[1];

		// Without obstacles in the match, the level asks for them where it has one
		Modified([](UNavModifierComponent&) {});
		Check(FPurrBuild::LevelText(World, { TEXT("navigation") }).Needs.Contains(TEXT("obstacles")), TEXT("a level that has one has obstacles in its match"));
		Gone(World);
		Solid(Lump(World, FVector(700, 300, 0)), FVector(40));
		Check(!FPurrBuild::LevelText(World, { TEXT("navigation") }).Needs.Contains(TEXT("obstacles")), TEXT("...and one whose NavMesh nothing solid changes has none"));
		Gone(World);

		Rooms.Paths(EMode::Dynamic);
		Solid(Lump(World, FVector(700, 300, 0)), FVector(200, 200, 25));
		Says(TEXT("is as wide and low as a floor, and may move"));
		UStaticMesh* Bare = DuplicateObject<UStaticMesh>(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")), GetTransientPackage());
		Bare->GetBodySetup()->RemoveSimpleCollision();
		Bare->GetBodySetup()->CollisionTraceFlag = CTF_UseComplexAsSimple;
		::Has<UStaticMeshComponent>(Lump(World, FVector(700, 300, 0)), [Bare](UStaticMeshComponent& Is) { Is.SetStaticMesh(Bare); Blocks(Is); });
		Says(TEXT("collides by its triangles alone"));

		// The plain one is known only once its level is read with what code points at
		AStaticMeshActor* Shelf = World->SpawnActor<AStaticMeshActor>(FVector(700, 300, 0), FRotator::ZeroRotator);
		Shelf->SetMobility(EComponentMobility::Movable);
		Shelf->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Shelf->SetActorLabel(TEXT("Shelf"));
		Lump(World, FVector(100, 300, 0))->Post = Shelf;
		{
			FListens Listens;
			const bool bBuilt = FPurrBuild::Build(World);
			Check(bBuilt && Listens.Said.Contains(TEXT("points at Shelf, whose StaticMeshComponent0 blocks the ground where it stood when paths were built")), *FString::Printf(TEXT("one that isn't simulated and may move is said: %s"), *Listens.Said.Left(500).Replace(TEXT("\n"), TEXT(" "))));
		}
		Shelf->Destroy();
		Gone(World);

		Rooms.Paths(EMode::Static);
		Modified([](UNavModifierComponent&) {});
		Says(TEXT("changes no paths over RecastNavMesh"));
		Put<AParcel>(World, FVector(700, 300, 0));
		const FPurrLevelText Coded = Text({ TEXT("navobstacle\tAParcel\tE:/Game/Source/Parcel.cpp:12") });
		const FPurrSaid* Line = Coded.Errors.FindByPredicate([](const FPurrSaid& One) { return One.Text.Contains(TEXT("This changes no paths over")); });
		Check(Line && Line->File == TEXT("E:/Game/Source/Parcel.cpp") && Line->Line == 12 && !Line->bError, *FString::Printf(TEXT("code that blocks a Static NavMesh is told so at its line: %s"), *All(Coded).Left(500)));
		Gone(World);
	}
}

void CheckObstacles(UPurrMatch* Match, UWorld* World)
{
	LeftOut();
	Said(World);
	Drawn(Match, World);
	Doors(Match, World);
	Coded(Match, World);
	Kinds(Match, World, EMode::DynamicModifiersOnly, TEXT("with Dynamic Modifiers Only"));
	Kinds(Match, World, EMode::Dynamic, TEXT("with Dynamic"));
}
