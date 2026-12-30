// The ground a level's Nav Mesh Bounds Volumes have made, walked in the match: many paths, straight walks and points, each
// held to what Unreal's own navigation answers of the same NavMesh, for two of the project's agents and without an area; a
// graph's nodes; areas laid all ways, which leave ground in long thin pieces; a level saved, and read with no navigation system; the tiles a World Partition's cells hold; and what the
// build says of ground that isn't there

#include "AIController.h"
#include "ActorFactories/ActorFactory.h"
#include "Builders/CubeBuilder.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Detour/DetourNavMesh.h"
#include "Engine/Engine.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "K2Node_MatchEvent.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "NavAreas/NavArea_LowHeight.h"
#include "NavAreas/NavArea_Obstacle.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavMesh/RecastNavMeshDataChunk.h"
#include "NavModifierVolume.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "PurrBuild.h"
#include "PurrCharacterMovement.h"
#include "PurrDrawing.h"
#include "PurrMatch.h"
#include "PurrNodes.h"
#include "PurrPathFollowing.h"
#include "PurrTestCheck.h"
#include "UObject/SavePackage.h"
#include "WorldPartition/NavigationData/NavigationDataChunkActor.h"
#include "navigation/Surveyor.h"
#include "navigation/Scout.h"
#include "paths/Chaser.h"

namespace
{
	const TCHAR* const YardLevel = TEXT("/Game/PurrGround/Yard");
	const FName Agents[] = { TEXT("Walker"), TEXT("Large") }; // Config/DefaultEngine.ini

	void Lay(UWorld* World, const FVector& Center, const FVector& Size, const FRotator& Turned = FRotator::ZeroRotator)
	{
		AStaticMeshActor* Made = World->SpawnActor<AStaticMeshActor>(Center, Turned);
		UStaticMeshComponent* Its = Made->GetStaticMeshComponent();
		Its->SetMobility(EComponentMobility::Movable); // A world that plays, as an earlier check leaves it, gives a static one no mesh
		Its->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Its->SetMobility(EComponentMobility::Static);
		Made->SetActorScale3D(Size / 100);
	}

	template <typename T> T* Volume(UWorld* World, const FVector& Center, const FVector& Size)
	{
		T* Made = World->SpawnActor<T>(Center, FRotator::ZeroRotator);
		UCubeBuilder* Box = NewObject<UCubeBuilder>();
		Box->X = Size.X;
		Box->Y = Size.Y;
		Box->Z = Size.Z;
		UActorFactory::CreateBrushForVolumeActor(Made, Box);
		return Made;
	}

	// 40 m across: a wall with a gap a Large one can't pass and an opening half of which is an obstacle's area, a ramp to a
	// platform one can walk under, and ground of its own that nobody gets to
	void Yard(UWorld* World)
	{
		Lay(World, FVector(0, 0, -50), FVector(4000, 4000, 100));
		Lay(World, FVector(0, 3500, -50), FVector(700, 700, 100));
		Lay(World, FVector(-900, 0, 150), FVector(2200, 40, 300));
		Lay(World, FVector(780, 0, 150), FVector(840, 40, 300));
		Lay(World, FVector(-1000, 1000, 390), FVector(800, 800, 20));
		const FVector Low(400, 1000, 0), High(-600, 1000, 400), Way = High - Low;
		const FRotator Up = FRotationMatrix::MakeFromXZ(Way, FVector::UpVector).Rotator();
		Lay(World, (Low + High) / 2 - Up.RotateVector(FVector(0, 0, 10)), FVector(Way.Size() + 40, 300, 20), Up);
		Volume<ANavModifierVolume>(World, FVector(1450, 0, 100), FVector(500, 300, 400))->SetAreaClass(UNavArea_Obstacle::StaticClass());
		Volume<ANavMeshBoundsVolume>(World, FVector(0, 1000, 200), FVector(4400, 6400, 1200));
	}

	// Obstacles' areas turned all ways: what's left of the ground between them is long thin pieces
	void Garden(UWorld* World)
	{
		Lay(World, FVector(0, 0, -50), FVector(6000, 6000, 100));
		Lay(World, FVector(0, 4500, -50), FVector(700, 700, 100));
		for (int32 i = 0; i < 49; i++)
		{
			ANavModifierVolume* One = Volume<ANavModifierVolume>(World, FVector(i % 7 * 800 - 2400 + i % 5 * 20, i / 7 * 800 - 2400 + i % 3 * 20, 100), FVector(200, 500, 400));
			One->SetActorRotation(FRotator(0, i * 11 % 90, 0));
			One->SetAreaClass(UNavArea_Obstacle::StaticClass());
		}
		Volume<ANavMeshBoundsVolume>(World, FVector(0, 1000, 200), FVector(6400, 8400, 1200));
	}

	// ...with the NavMesh of each agent, as Build Paths leaves it
	UNavigationSystemV1* Paths(UWorld* World, FNavigationSystemRunMode Mode)
	{
		FNavigationSystem::AddNavigationSystemToWorld(*World, Mode);
		UNavigationSystemV1* System = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		if (System)
		{
			System->Build();
		}
		return System;
	}

	ARecastNavMesh* Of(UWorld* World, FName Agent)
	{
		for (TActorIterator<ARecastNavMesh> Nav(World); Nav; ++Nav)
		{
			if (Nav->GetConfig().Name == Agent)
			{
				return *Nav;
			}
		}
		return nullptr;
	}

	// ...with ground to stand on
	bool HasGround(UWorld* World, UNavigationSystemV1* System, FName Agent)
	{
		FNavLocation Any;
		ARecastNavMesh* Nav = Of(World, Agent);
		return System && Nav && System->GetRandomPoint(Any, Nav);
	}

	// What of a build's is the NavMeshes'
	FString Baked()
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *(FPaths::ProjectIntermediateDir() / TEXT("PurrSource/navmeshes.purrbake")));
		return Text;
	}

	void Until(UPurrMatch* Match, int32 Ticks)
	{
		for (int32 Frame = 0; Frame < 60 && Match->GetTick() < Ticks; Frame++)
		{
			Match->Advance(1 / 60.0f);
		}
	}

	struct FOff
	{
		int32 Count = 0;
		double Most = 0;

		void Take(double By, double May, const TCHAR* What, int32 i, const ASurveyor& Of)
		{
			Most = FMath::Max(Most, By);
			if (By > May && ++Count <= 6)
			{
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s of %d is %g off, from %s to %s: way %d, %g long, ends at %s, stops at %s, ground %s"), What, i, By, *Of.Starts[i].ToString(), *Of.Goals[i].ToString(),
					Of.Ways[i], Of.Lengths[i], *Of.Ends[i].ToString(), *Of.Stops[i].ToString(), *Of.Grounds[i].ToString());
			}
		}
	};

	// What it found, held to Unreal's own answers
	void Hold(UWorld* World, UNavigationSystemV1* System, const ASurveyor& Its, ARecastNavMesh* Nav, const TCHAR* What)
	{
		FSharedNavQueryFilter Filter = Nav->GetDefaultQueryFilter()->GetCopy();
		if (Its.bNoObstacles)
		{
			Filter->SetExcludedArea(Nav->GetAreaID(UNavArea_Obstacle::StaticClass()));
		}
		const int32 Asked = Its.Starts.Num();
		if (Its.Ways.Num() != Asked)
		{
			Check(false, *FString::Printf(TEXT("%s: %d paths of %d"), What, Its.Ways.Num(), Asked));
			return;
		}
		int32 Whole = 0, Partial = 0, Clear = 0, Held = 0, Shorter = 0;
		double Matchs = 0, Unreals = 0;
		// An area dearer than plain ground is left the cheapest way, not the shortest: lengths tell nothing of a path from one
		const auto IsPlain = [Nav, &Filter](const FVector& At)
		{
			FNavLocation On;
			return Nav->ProjectPoint(At, On, FVector(5, 5, 60), Filter) && Nav->GetAreaClass(Nav->GetPolyAreaID(On.NodeRef)) == Nav->GetAreaClass(RECAST_DEFAULT_AREA);
		};
		FOff Reached, Longer, Ends, Stops, Grounds;
		for (int32 i = 0; i < Asked; i++)
		{
			const FVector From = Its.Starts[i], To = Its.Goals[i];
			const FPathFindingResult Path = System->FindPathSync(FPathFindingQuery(nullptr, *Nav, From, To, Filter));
			const bool bWhole = Path.IsSuccessful() && !Path.IsPartial();
			Reached.Take((Its.Ways[i] == int32(EPathStatus::Complete)) != bWhole, 0, TEXT("the way"), i, Its);
			bWhole ? Whole++ : Partial++;
			if (bWhole)
			{
				const double Length = Path.Path->GetLength();
				if (IsPlain(From) && IsPlain(To))
				{
					// Which way round something is the shorter is a guess in either search, so one path may be longer: all of them aren't
					Longer.Take(100 * (Its.Lengths[i] / FMath::Max(Length, 1.0) - 1), 25, TEXT("the length, in percent,"), i, Its);
					Held++;
					Shorter += Its.Lengths[i] < Length - 5;
					Matchs += Its.Lengths[i];
					Unreals += Length;
				}
				Ends.Take(FVector::Dist(Its.Ends[i], Path.Path->GetPathPoints().Last().Location), 15, TEXT("the end"), i, Its);
			}
			FVector Stop = To;
			const bool bBlocked = UNavigationSystemV1::NavigationRaycast(World, From, To, Stop, nullptr) && !Its.bNoObstacles;
			if (Nav == System->GetDefaultNavDataInstance() && !Its.bNoObstacles) // The only one that call asks
			{
				Clear += !bBlocked;
				Stops.Take(bBlocked != Its.Blocked[i] ? 10000 : FVector::Dist2D(bBlocked ? Stop : To, Its.Stops[i]), 5, TEXT("the stop"), i, Its);
			}
			FNavLocation Ground;
			const FVector Over = To + FVector(0, 0, 100);
			if (Nav->ProjectPoint(Over, Ground, FVector(50, 50, 250), Filter))
			{
				Grounds.Take(FVector::Dist(Over, Its.Grounds[i]) - FVector::Dist(Over, Ground.Location), 5, TEXT("the ground"), i, Its);
			}
		}
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %d go all the way and %d don't, %d clear; of %d held to their length, %.0f in all to Unreal's %.0f, %d are shorter and one is %.1f%% longer, %g off at the end, %g at a stop, %g farther to the ground"), What, Whole, Partial, Clear,
			Held, Matchs, Unreals, Shorter, Longer.Most, Ends.Most, Stops.Most, Grounds.Most);
		Check(Whole > Asked / 3 && Partial > 0 && !Reached.Count, *FString::Printf(TEXT("%s: the match's paths get where Unreal's do"), What));
		Check(Held > Asked / 4 && !Longer.Count && Matchs < Unreals * 1.01 && !Ends.Count, *FString::Printf(TEXT("%s: and are no longer in all, to the same place"), What));
		Check(!Stops.Count && !Grounds.Count, *FString::Printf(TEXT("%s: straight walks stop where Unreal's do, and the ground is where Unreal has it"), What));
	}

	void Survey(UPurrMatch* Match, UWorld* World, UNavigationSystemV1* System)
	{
		const struct
		{
			FName Agent;
			bool bNoObstacles;
			const TCHAR* What;
		} Kinds[] = { { NAME_None, false, TEXT("the first agent") }, { NAME_None, true, TEXT("without the obstacle") }, { TEXT("large"), false, TEXT("a Large one") } };
		TArray<ASurveyor*> All;
		FMath::RandInit(31);
		FMath::SRandInit(31);
		for (const auto& Kind : Kinds)
		{
			ASurveyor* Made = World->SpawnActor<ASurveyor>();
			ARecastNavMesh* Nav = Of(World, Kind.Agent.IsNone() ? Agents[0] : Agents[1]);
			for (int32 i = 0; i < 400; i++)
			{
				FNavLocation From, To;
				System->GetRandomPoint(From, Nav);
				System->GetRandomPoint(To, Nav);
				if (Kind.bNoObstacles && (Nav->GetAreaClass(Nav->GetPolyAreaID(From.NodeRef)) != Nav->GetAreaClass(RECAST_DEFAULT_AREA) || Nav->GetAreaClass(Nav->GetPolyAreaID(To.NodeRef)) != Nav->GetAreaClass(RECAST_DEFAULT_AREA)))
				{
					continue; // In the match who stands on ground that isn't theirs goes from the nearest that is
				}
				Made->Starts.Add(From.Location);
				Made->Goals.Add(To.Location);
			}
			Made->Agent.Name = Kind.Agent;
			Made->bNoObstacles = Kind.bNoObstacles;
			All.Add(Made);
		}
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with the ground of two agents builds"));
		Until(Match, 8);
		for (int32 i = 0; i < All.Num(); i++)
		{
			Hold(World, System, *All[i], Of(World, i == 2 ? Agents[1] : Agents[0]), Kinds[i].What);
		}
		Match->Stop();
		for (ASurveyor* One : All)
		{
			One->Destroy();
		}
	}

	// Polygons with a side that two of Unreal's own triangles of it have, one of them over the other
	int32 Overlaid(const ARecastNavMesh& Nav)
	{
		int32 Count = 0;
		const dtNavMesh& Mesh = *Nav.GetRecastMesh();
		for (int32 i = 0; i < Mesh.getMaxTiles(); i++)
		{
			const dtMeshTile* Tile = Mesh.getTile(i);
			for (int32 k = 0; Tile && Tile->header && k < Tile->header->polyCount; k++)
			{
				TSet<FIntPoint> Sides;
				bool bTwice = false;
				const dtPolyDetail& Its = Tile->detailMeshes[k];
				for (int32 At = 0; Tile->polys[k].getType() == DT_POLYTYPE_GROUND && At < Its.triCount * 3; At++)
				{
					const unsigned char* Triangle = &Tile->detailTris[(Its.triBase + At / 3) * 4];
					bool bHad = false;
					Sides.Add(FIntPoint(Triangle[At % 3], Triangle[(At + 1) % 3]), &bHad);
					bTwice |= bHad;
				}
				Count += bTwice;
			}
		}
		return Count;
	}

	// ...and how many sides the build gave to two triangles on the same side of it
	int32 Doubled()
	{
		int32 Count = 0;
		FString Text = Baked(), Its;
		while (Text.Split(TEXT("\"indices\": ["), nullptr, &Text) && Text.Split(TEXT("]"), &Its, nullptr))
		{
			TArray<FString> Corners;
			Its.ParseIntoArray(Corners, TEXT(","));
			TSet<FIntPoint> Sides;
			for (int32 i = 0; i < Corners.Num(); i++)
			{
				bool bHad = false;
				Sides.Add(FIntPoint(FCString::Atoi(*Corners[i]), FCString::Atoi(*Corners[i % 3 == 2 ? i - 2 : i + 1])), &bHad);
				Count += bHad;
			}
		}
		return Count;
	}

	void Pieces(UPurrMatch* Match, UWorld* World, UNavigationSystemV1* System)
	{
		ARecastNavMesh* Nav = Of(World, Agents[0]);
		const int32 Many = Overlaid(*Nav) + Overlaid(*Of(World, Agents[1]));
		ASurveyor* Made = World->SpawnActor<ASurveyor>();
		const auto IsObstacle = [Nav](const FNavLocation& At) { return Nav->GetAreaClass(Nav->GetPolyAreaID(At.NodeRef)) == UNavArea_Obstacle::StaticClass(); };
		FMath::RandInit(47);
		FMath::SRandInit(47);
		for (int32 i = 0; i < 600; i++)
		{
			FNavLocation From, To;
			System->GetRandomPoint(From, Nav);
			System->GetRandomPoint(To, Nav);
			if (!IsObstacle(From) && !IsObstacle(To))
			{
				Made->Starts.Add(From.Location);
				Made->Goals.Add(To.Location);
			}
		}
		Made->bNoObstacles = true;
		Check(FPurrBuild::Build(World) && Match->Start(FString()), TEXT("a level with obstacles' areas all ways builds"));
		Until(Match, 8);
		const int32 Twice = Doubled();
		Check(Many > 0 && Twice == 0, *FString::Printf(TEXT("%d of its polygons have triangles over each other in Unreal, and %d sides in the match"), Many, Twice));
		Hold(World, System, *Made, Nav, TEXT("between obstacles' areas"));
		Match->Stop();
		Made->Destroy();
	}

	// One that has nothing of its own to walk by, and a graph that asks the same
	void Walk(UPurrMatch* Match, UWorld* World)
	{
		const FVector From(-1500, -1000, 0), To(-1000, 1000, 400);
		AScout* Scout = World->SpawnActor<AScout>(From, FRotator::ZeroRotator);
		Scout->Goal = To;

		FFlowDrawing On(TEXT("BP_Pathfinder"), ASimulatedActor::StaticClass());
		On.Variable(TEXT("Corners"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get(), EPinContainerType::Array));
		On.Variable(TEXT("Round"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get(), EPinContainerType::Array));
		for (const TCHAR* Name : { TEXT("Ground"), TEXT("Stop") })
		{
			On.Variable(Name, FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
		}
		for (const TCHAR* Name : { TEXT("Blocked"), TEXT("OnGround") })
		{
			On.Variable(Name, FDrawing::Type(S::PC_Boolean));
		}
		On.Variable(TEXT("Mask"), FDrawing::Type(S::PC_Int));
		On.Compile();
		UClass* Nodes = UPurrMatchNodes::StaticClass();
		const FString Start = TEXT("-1500, -1000, 0"), End = TEXT("-1000, 1000, 400");
		On.From(On.Event(TEXT("OnSpawned")));
		UEdGraphNode* Path = On.Do(On.Call(Nodes, TEXT("MatchNavigationFindPath")));
		On.Say(Path, TEXT("From"), *Start);
		On.Say(Path, TEXT("To"), *End);
		On.Wire(Path, TEXT("Corners"), On.Do(On.Set(TEXT("Corners"))), TEXT("Corners"));
		UEdGraphNode* Area = On.Call(Nodes, TEXT("MatchNavigationAreaMask"));
		On.Choose(Area, TEXT("Area"), UNavArea_Obstacle::StaticClass());
		On.Keep(TEXT("Mask"), Area);
		UEdGraphNode* Not = On.Call(UKismetMathLibrary::StaticClass(), TEXT("Not_Int"));
		On.Wire(Area, TEXT("ReturnValue"), Not, TEXT("A"));
		UEdGraphNode* Large = On.Do(On.Call(Nodes, TEXT("MatchNavigationFindPath")));
		On.Say(Large, TEXT("From"), *Start);
		On.Say(Large, TEXT("To"), *End);
		On.Say(Large, TEXT("Agent"), TEXT("Large"));
		On.Wire(Not, TEXT("ReturnValue"), Large, TEXT("AreaMask"));
		On.Wire(Large, TEXT("Corners"), On.Do(On.Set(TEXT("Round"))), TEXT("Round"));
		UEdGraphNode* Ray = On.Do(On.Call(Nodes, TEXT("MatchNavigationRaycast")));
		On.Say(Ray, TEXT("From"), *Start);
		On.Say(Ray, TEXT("To"), *End);
		On.Keep(TEXT("Blocked"), Ray);
		On.Wire(Ray, TEXT("Stop"), On.Do(On.Set(TEXT("Stop"))), TEXT("Stop"));
		UEdGraphNode* Near = On.Do(On.Call(Nodes, TEXT("MatchNavigationNearest")));
		On.Say(Near, TEXT("Point"), TEXT("0, 0, 50"));
		On.Keep(TEXT("OnGround"), Near);
		On.Wire(Near, TEXT("OnGround"), On.Do(On.Set(TEXT("Ground"))), TEXT("Ground"));
		ASimulatedActor* Drawn = World->SpawnActor<ASimulatedActor>(On.Compile());

		const bool bBuilt = FPurrBuild::Build(World);
		for (const UEdGraphNode* Node : On.Graph->Nodes)
		{
			if (Node->bHasCompilerMessage)
			{
				UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %s"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Node->ErrorMsg);
			}
		}
		Check(bBuilt && Match->Start(FString()), TEXT("a graph that asks for paths builds"));
		Until(Match, 40);
		Check(Scout->Way == EPathStatus::Complete && Scout->Corners.Num() > 3 && FVector::Dist(Scout->GetActorLocation(), To) < 15, *FString::Printf(TEXT("a walker gets up on the platform, by %d corners, to %s"), Scout->Corners.Num(), *Scout->GetActorLocation().ToString()));
		const TArray<FVector> Corners = Read<TArray<FVector>>(Drawn, TEXT("Corners")), Round = Read<TArray<FVector>>(Drawn, TEXT("Round"));
		Check(Corners == Scout->Corners, TEXT("a graph's path is the one C++ finds"));
		Check(Round.Num() > 3 && Round != Corners && FVector::Dist(Round.Last(), To) < 60, *FString::Printf(TEXT("and a Large one's goes round by where it fits: %d corners"), Round.Num()));
		Check(FMath::IsPowerOfTwo(Read<int32>(Drawn, TEXT("Mask"))) && Read<int32>(Drawn, TEXT("Mask")) > 1, TEXT("an area's mask in a graph is its bit"));
		Check(Read<bool>(Drawn, TEXT("Blocked")) && FMath::Abs(Read<FVector>(Drawn, TEXT("Stop")).Y + 60) < 40, *FString::Printf(TEXT("a straight walk ends at the wall: %s"), *Read<FVector>(Drawn, TEXT("Stop")).ToString()));
		Check(Read<bool>(Drawn, TEXT("OnGround")) && FMath::Abs(Read<FVector>(Drawn, TEXT("Ground")).Z) < 25, *FString::Printf(TEXT("and the ground nearest the wall is beside it: %s"), *Read<FVector>(Drawn, TEXT("Ground")).ToString()));
		Match->Stop();

		// What no level's ground answers is said on the node that asks
		On.Say(Large, TEXT("Agent"), TEXT("Huge"));
		On.Choose(Area, TEXT("Area"), UNavArea_LowHeight::StaticClass());
		On.Compile();
		Check(!FPurrBuild::Build(World) && Large->bHasCompilerMessage && Large->ErrorType == EMessageSeverity::Error && Large->ErrorMsg.Contains(TEXT("the agent \"Huge\"")), *FString::Printf(TEXT("an agent with no ground is said on its node: %s"), *Large->ErrorMsg));
		// (a mask has no line of its own: it's said on the node that takes it)
		const bool bArea = On.Graph->Nodes.ContainsByPredicate([](const UEdGraphNode* Node)
		{
			return Node->bHasCompilerMessage && Node->ErrorType == EMessageSeverity::Warning && Node->ErrorMsg.Contains(TEXT("UNavArea_LowHeight"));
		});
		Check(bArea, TEXT("and an area that no ground is of, on the node that takes its mask"));
		Scout->Destroy();
		Drawn->Destroy();
	}

	// Where a Purr Path Following goes, and an AI Controller's Character beside it in a world of its own
	struct FWalk
	{
		const TCHAR* What;
		FVector From, To;
		bool bToOne = false; // Who stands there, and not the place
		float Radius = 34, HalfHeight = 88; // Whose ground it walks is by its capsule: a Character's of 176 cm fits a Large one's alone
	};
	const FWalk Walks[] = {
		{ TEXT("round the wall"), FVector(-1500, -1000, 73), FVector(-1700, 500, 0), false, 30, 70 },
		{ TEXT("up on the platform"), FVector(600, 1500, 91), FVector(-1000, 1000, 400) },
		{ TEXT("to ground nobody gets to"), FVector(800, 1600, 91), FVector(0, 3500, 0) },
		{ TEXT("to another"), FVector(500, -1500, 91), FVector(-1000, -1700, 91), true },
		{ TEXT("into a box its ground doesn't know of"), FVector(900, -1000, 91), FVector(1800, -1000, 0) },
		{ TEXT("as one larger than any agent, up to a wall"), FVector(700, -1700, 113), FVector(700, -170, 0), false, 120, 110 },
	};
	constexpr float NearOne = 150;
	constexpr int32 Longest = 700;

	void Unknown(UWorld* World) // Not in the ground: what stops the last
	{
		AStaticMeshActor* Made = World->SpawnActor<AStaticMeshActor>(FVector(1400, -1000, 150), FRotator::ZeroRotator);
		Made->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Made->GetStaticMeshComponent()->SetCanEverAffectNavigation(false);
		Made->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Made->GetStaticMeshComponent()->SetMobility(EComponentMobility::Static);
		Made->SetActorScale3D(FVector(0.4, 5, 3));
	}

	struct FWent
	{
		int32 At = 0; // The tick it was done in, from its order. 0 for never
		FVector Where = FVector::ZeroVector;
		int32 How = -1;
		bool bThere = false;
		TArray<FVector> By; // Where it was, ten times a second
		TArray<FVector> Points; // Its path's
	};

	TArray<FWent> UnrealsOwn()
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		World->GetWorldSettings()->NotifyBeginPlay();
		World->GetWorldSettings()->NotifyMatchStarted();
		Yard(World);
		Unknown(World);
		Paths(World, FNavigationSystemRunMode::GameMode);
		constexpr int32 Num = UE_ARRAY_COUNT(Walks);
		TArray<FWent> Went;
		Went.SetNum(Num);
		TArray<ACharacter*> Men;
		TArray<AAIController*> Minds;
		const auto Man = [World](const FVector& At, float Radius = 34, float HalfHeight = 88)
		{
			FActorSpawnParameters How;
			How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ACharacter* Made = World->SpawnActor<ACharacter>(At, FRotator::ZeroRotator, How);
			Made->GetCapsuleComponent()->SetCapsuleSize(Radius, HalfHeight);
			Made->GetCharacterMovement()->UpdateNavAgent(*Made->GetCapsuleComponent());
			return Made;
		};
		int32 Tick = 0;
		for (int32 i = 0; i < Num; i++)
		{
			Men.Add(Man(Walks[i].From, Walks[i].Radius, Walks[i].HalfHeight));
			Minds.Add(World->SpawnActor<AAIController>());
			Minds[i]->Possess(Men[i]);
			Minds[i]->GetPathFollowingComponent()->OnRequestFinished.AddLambda([&Went, &Men, &Minds, &Tick, i](FAIRequestID, const FPathFollowingResult& Result)
			{
				Went[i].At = Went[i].At ? Went[i].At : Tick;
				Went[i].Where = Men[i]->GetActorLocation();
				Went[i].How = Result.Code;
				Went[i].bThere = Minds[i]->GetPathFollowingComponent()->DidMoveReachGoal();
			});
		}
		for (; Tick < Longest; Tick++)
		{
			for (int32 i = 0; i < Num && Tick == 10; i++)
			{
				if (Walks[i].bToOne)
				{
					Minds[i]->MoveToActor(Man(Walks[i].To), NearOne);
				}
				else
				{
					Minds[i]->MoveToLocation(Walks[i].To);
				}
			}
			GFrameCounter++;
			World->Tick(LEVELTICK_All, 1 / 60.0f);
			for (int32 i = 0; i < Num && Tick % 6 == 0; i++)
			{
				Went[i].By.Add(Men[i]->GetActorLocation());
			}
			for (int32 i = 0; i < Num && Tick == 12; i++)
			{
				if (const FNavPathSharedPtr Its = Minds[i]->GetPathFollowingComponent()->GetPath())
				{
					for (const FNavPathPoint& Point : Its->GetPathPoints()) Went[i].Points.Add(Point.Location);
				}
			}
		}
		for (AActor* One : FActorRange(World)) One->RouteEndPlay(EEndPlayReason::LevelTransition);
		World->DestroyWorld(true);
		World->SetPhysicsScene(nullptr);
		GEngine->DestroyWorldContext(World);
		return Went;
	}

	FString Said(const TArray<FVector>& Points, int32 Each = 1)
	{
		FString All;
		for (int32 i = 0; i < Points.Num(); i += Each) All += FString::Printf(TEXT(" (%.0f %.0f %.0f)"), Points[i].X, Points[i].Y, Points[i].Z);
		return All;
	}

	// How far a point is from a line of others, on the ground
	double Off(const FVector& At, const TArray<FVector>& Line)
	{
		double Least = MAX_dbl;
		for (int32 i = 1; i < Line.Num(); i++)
		{
			Least = FMath::Min(Least, FMath::PointDistToSegment(FVector(At.X, At.Y, 0), FVector(Line[i - 1].X, Line[i - 1].Y, 0), FVector(Line[i].X, Line[i].Y, 0)));
		}
		return Least;
	}

	// One whose agent the level has no ground of, or that has none at all
	void Lost(UWorld* World, FName Agent, const TCHAR* What)
	{
		AChaser* One = World->SpawnActor<AChaser>(FVector(0, 0, 91), FRotator::ZeroRotator);
		One->SetActorLabel(TEXT("Guard"));
		One->Path->Agent = Agent;
		FListens Listens;
		const bool bRefused = !FPurrBuild::Build(World);
		Check(bRefused && Listens.Said.Contains(What), *FString::Printf(TEXT("one with no ground is said by its name: %s"), *Listens.Said.Left(400).Replace(TEXT("\n"), TEXT(" "))));
		One->Destroy();
	}

	void Follow(UPurrMatch* Match, UWorld* World)
	{
		const TArray<FWent> Unreals = UnrealsOwn();
		const TSet<AActor*> Before([&] { TSet<AActor*> Has; for (TActorIterator<AActor> One(World); One; ++One) Has.Add(*One); return Has; }());
		FActorSpawnParameters Always;
		Always.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Unknown(World);
		TArray<AChaser*> Its;
		for (const FWalk& One : Walks)
		{
			AChaser* Made = World->SpawnActor<AChaser>(One.From, FRotator::ZeroRotator, Always);
			Made->Goal = One.To;
			Made->Lane = Its.Add(Made);
			Made->FindComponentByClass<UCapsuleComponent>()->SetCapsuleSize(One.Radius, One.HalfHeight);
			if (One.bToOne)
			{
				AChaser* Stands = World->SpawnActor<AChaser>(One.To, FRotator::ZeroRotator, Always);
				Stands->GoAt = MAX_int32;
				Made->Prey = Stands;
			}
		}
		// Ground its own code makes, a raft that goes along, and who crosses it
		World->SpawnActor<ARaft>(FVector(0, -6000, 0), FRotator::ZeroRotator);
		Lay(World, FVector(0, -6600, -50), FVector(1000, 1600, 100)); // What stands under it all along
		AChaser* Rides = World->SpawnActor<AChaser>(FVector(-400, -6000, 111), FRotator::ZeroRotator, Always);
		Rides->Goal = FVector(400, -5900, 20);

		// A Blueprint's: sent once everything has spawned, its end heard, and a raft that a graph gives its ground
		FFlowDrawing On(TEXT("BP_Follower"), ASimulatedActor::StaticClass());
		USimpleConstructionScript* Parts = On.Blueprint->SimpleConstructionScript;
		USCS_Node* Capsule = Parts->CreateNode(UCapsuleComponent::StaticClass(), TEXT("Capsule"));
		CastChecked<UCapsuleComponent>(Capsule->ComponentTemplate)->SetCapsuleSize(34, 88);
		CastChecked<UCapsuleComponent>(Capsule->ComponentTemplate)->SetCollisionProfileName(TEXT("Pawn"));
		Parts->AddNode(Capsule);
		Parts->AddNode(Parts->CreateNode(UPurrCharacterMovement::StaticClass(), TEXT("Movement")));
		USCS_Node* Path = Parts->CreateNode(UPurrPathFollowing::StaticClass(), TEXT("Path"));
		Parts->AddNode(Path);
		On.Variable(TEXT("Goal"), FDrawing::Type(S::PC_Struct, TBaseStructure<FVector>::Get()));
		On.Variable(TEXT("Heard"), FDrawing::Type(S::PC_Int));
		On.Variable(TEXT("There"), FDrawing::Type(S::PC_Boolean));
		On.Variable(TEXT("Asked"), FDrawing::Type(S::PC_Byte, StaticEnum<EMoveRequestResult>()));
		On.Variable(TEXT("How"), FDrawing::Type(S::PC_Byte, StaticEnum<EMoveResult>()));
		On.Compile();
		On.From(On.Event(TEXT("OnSpawned")));
		On.Do(On.Call(UKismetSystemLibrary::StaticClass(), TEXT("DelayUntilNextTick")));
		UEdGraphNode* Go = On.Do(On.Call(UPurrPathFollowing::StaticClass(), TEXT("MoveToLocation")));
		On.Wire(On.Get(TEXT("Path")), TEXT("Path"), Go, TEXT("self"));
		On.Wire(On.Get(TEXT("Goal")), TEXT("Goal"), Go, TEXT("Dest"));
		On.Say(Go, TEXT("Radius"), TEXT("20"));
		On.Keep(TEXT("Asked"), Go);
		UEdGraphNode* Done = On.Add<UK2Node_MatchEvent>([](UK2Node_MatchEvent* Node) { Node->Event = FMoveCompleted::StaticStruct(); });
		GetDefault<S>()->SplitPin(On.Pin(Done, TEXT("Event"), EGPD_Output));
		On.From(Done);
		On.Wire(Done, TEXT("Event_Result"), On.Do(On.Set(TEXT("How"))), TEXT("How"));
		On.Grow(TEXT("Heard"));
		UEdGraphNode* Reached = On.Call(UPurrPathFollowing::StaticClass(), TEXT("DidMoveReachGoal"));
		On.Wire(On.Get(TEXT("Path")), TEXT("Path"), Reached, TEXT("self"));
		On.Keep(TEXT("There"), Reached);
		UClass* Follower = On.Compile();
		const auto Sent = [&](const FVector& From, const FVector& To)
		{
			ASimulatedActor* Made = World->SpawnActor<ASimulatedActor>(Follower, From, FRotator::ZeroRotator, Always);
			*Made->GetClass()->FindPropertyByName(TEXT("Goal"))->ContainerPtrToValuePtr<FVector>(Made) = To;
			return Made;
		};
		FFlowDrawing Raft(TEXT("BP_Raft"), ASimulatedActor::StaticClass());
		Raft.Variable(TEXT("Floor"), FDrawing::Type(S::PC_Struct, FMatchMesh::StaticStruct()));
		Raft.Compile();
		Raft.From(Raft.Event(TEXT("OnSpawned")));
		UEdGraphNode* Grid = Raft.Do(Raft.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchMeshAddGrid")));
		Raft.Wire(Raft.Get(TEXT("Floor")), TEXT("Floor"), Grid, TEXT("Mesh"));
		Raft.Say(Grid, TEXT("Size"), TEXT("(X=1000,Y=1000)"));
		Raft.Say(Grid, TEXT("Cells"), TEXT("(X=1,Y=1)"));
		UEdGraphNode* Nav = Raft.Do(Raft.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchNavMeshFromMesh")));
		Raft.Wire(Raft.Get(TEXT("Floor")), TEXT("Floor"), Nav, TEXT("Mesh"));
		UEdGraphNode* Lays = Raft.Do(Raft.Call(UPurrMatchNodes::StaticClass(), TEXT("MatchNavigationSetGround")));
		Raft.Wire(Nav, TEXT("ReturnValue"), Lays, TEXT("Ground"));
		World->SpawnActor<ASimulatedActor>(Raft.Compile(), FVector(0, -9000, 0), FRotator::ZeroRotator);
		Lay(World, FVector(0, -9000, -50), FVector(1000, 1000, 100)); // What it stands on there
		ASimulatedActor* Drawn[] = { Sent(FVector(1700, 1700, 91), FVector(1200, 1300, 0)), Sent(FVector(-400, -9000, 91), FVector(400, -8800, 0)) };

		const bool bBuilt = FPurrBuild::Build(World);
		for (const FDrawing* Of : { static_cast<const FDrawing*>(&On), static_cast<const FDrawing*>(&Raft) })
		{
			for (const UEdGraphNode* Node : Of->Graph->Nodes)
			{
				if (Node->bHasCompilerMessage)
				{
					UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: %s"), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), *Node->ErrorMsg);
				}
			}
		}
		Check(bBuilt && Match->Start(FString()), TEXT("a level whose Actors walk by a Purr Path Following builds"));
		TArray<TArray<FVector>> By;
		By.SetNum(Its.Num());
		for (int32 Frame = 0; Frame < Longest * 2 && Match->GetTick() < Longest; Frame++)
		{
			Match->Advance(1 / 60.0f);
			for (int32 i = 0; i < Its.Num() && Match->GetTick() == 40; i++)
			{
				const UPurrPathFollowing* Walk = Its[i]->Path;
				const TArray<FVector> Points = Walk->GetPathPoints();
				const bool bGoes = Walk->GetMoveStatus() == EMoveStatus::Moving && Points.Num() > 1 && Walk->GetImmediateMoveDestination() != FVector::ZeroVector && Walk->HasPartialPath() == (i == 2);
				Check(bGoes && Walk->GoalActor == Its[i]->Prey, *FString::Printf(TEXT("this machine sees one go %s, by %d points"), Walks[i].What, Points.Num()));
			}
			for (int32 i = 0; i < Its.Num() && Frame % 6 == 0; i++)
			{
				By[i].Add(Its[i]->GetActorLocation());
			}
		}
		for (int32 i = 0; i < Its.Num(); i++)
		{
			const AChaser& One = *Its[i];
			const FWent& Is = Unreals[i];
			double Far = 0;
			for (const FVector& At : By[i])
			{
				Far = FMath::Max(Far, Off(At, Is.By));
			}
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      %s: Unreal's is done in tick %d at %s, result %d, there %d; the match's in tick %d at %s, result %d, there %d, %d events, %.0f cm off its way at most"), Walks[i].What,
				Is.At, *Is.Where.ToCompactString(), Is.How, Is.bThere, One.CameAt, *One.CameTo.ToCompactString(), int32(One.Came), One.Path->DidMoveReachGoal(), One.Moves, Far);
			UE_LOG(LogTemp, Display, TEXT("PURR_TEST      Unreal's path is%s, and it went by%s"), *Said(Is.Points), *Said(Is.By, 5));
			const int32 Result = Is.How == EPathFollowingResult::Success ? int32(EMoveResult::Success) : Is.How == EPathFollowingResult::Blocked ? int32(EMoveResult::Blocked) : -1;
			Check(One.Moves == 1 && int32(One.Came) == Result && One.Path->DidMoveReachGoal() == Is.bThere, *FString::Printf(TEXT("%s, it ends as an AI Controller's move does"), Walks[i].What));
			Check(FMath::Abs(One.CameAt - Is.At) <= 6 + Is.At / 20 && FVector::Dist(One.CameTo, Is.Where) < 40 && Far < 60, *FString::Printf(TEXT("%s, by its way, when and where that does"), Walks[i].What));
		}
		Check(Rides->Moves == 1 && Rides->Came == EMoveResult::Success && Rides->Path->DidMoveReachGoal(), *FString::Printf(TEXT("one crosses a raft whose own code makes its ground: at %s"), *Rides->CameTo.ToString()));
		for (const ASimulatedActor* One : Drawn)
		{
			const FVector At = One->GetActorLocation(), To = Read<FVector>(One, TEXT("Goal"));
			Check(Read<uint8>(One, TEXT("Asked")) == uint8(EMoveRequestResult::RequestSuccessful) && Read<uint8>(One, TEXT("How")) == uint8(EMoveResult::Success) && Read<int32>(One, TEXT("Heard")) == 1 && Read<bool>(One, TEXT("There")) && FVector::Dist2D(At, To) < 60,
				*FString::Printf(TEXT("a graph sends one to %s and hears it come: it's at %s"), *To.ToCompactString(), *At.ToCompactString()));
		}
		Match->Stop();

		// Nothing to walk, and an agent none of the ground is for
		const auto Says = [World](const TCHAR* What, const TCHAR* Whose)
		{
			FListens Listens;
			const bool bRefused = !FPurrBuild::Build(World);
			Check(bRefused && Listens.Said.Contains(What) && Listens.Said.Contains(Whose), *FString::Printf(TEXT("the build says it: %s"), *Listens.Said.Left(400).Replace(TEXT("\n"), TEXT(" "))));
		};
		for (TActorIterator<ARaft> One(World); One; ++One) One->Destroy();
		for (TActorIterator<ASimulatedActor> One(World); One; ++One) if (One->GetClass() == Raft.Blueprint->GeneratedClass) One->Destroy();
		Raft.Blueprint->SimpleConstructionScript->AddNode(Raft.Blueprint->SimpleConstructionScript->CreateNode(UPurrPathFollowing::StaticClass(), TEXT("Path")));
		ASimulatedActor* Lame = World->SpawnActor<ASimulatedActor>(Raft.Compile(), FVector(0, -9000, 0), FRotator::ZeroRotator);
		Lame->SetActorLabel(TEXT("Lame"));
		Says(TEXT("has a Purr Path Following and no Purr Character Movement"), TEXT("Lame"));
		Lame->Destroy();
		Lost(World, TEXT("Tiny"), TEXT("Guard has a Purr Path Following that walks the NavMesh of the agent \"Tiny\""));
		for (TActorIterator<AActor> One(World); One; ++One)
		{
			if (!Before.Contains(*One))
			{
				One->Destroy();
			}
		}
	}

	// Saved, and read as another level of a match is, with no navigation system; and with its tiles in cells of their own
	void Saved()
	{
		UPackage* Package = CreatePackage(YardLevel);
		UWorld* Level = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Yard"), Package);
		Level->SetFlags(RF_Public | RF_Standalone);
		Yard(Level);
		Level->SpawnActor<AScout>(FVector(-1500, -1000, 0), FRotator::ZeroRotator);
		UNavigationSystemV1* System = Paths(Level, FNavigationSystemRunMode::EditorMode);
		Check(HasGround(Level, System, Agents[0]) && HasGround(Level, System, Agents[1]) && FPurrBuild::Build(Level), TEXT("a level the editor has open builds with its ground"));
		const FString Whole = Baked();
		Check(Whole.Contains(TEXT("\"agent\": \"Walker\", \"first\": true")) && Whole.Contains(TEXT("\"agent\": \"Large\"")), TEXT("that of each agent, and the first told"));

		// Its tiles where a World Partition has them: in the Actors of its cells
		FBox Bounds(ForceInit);
		ANavigationDataChunkActor* Cells[2];
		for (int32 i = 0; i < 2; i++)
		{
			Cells[i] = Level->SpawnActor<ANavigationDataChunkActor>();
			Cells[i]->CollectNavData(FBox(FVector(i ? 1 : -9000, -9000, -9000), FVector(i ? 9000 : 0, 9000, 9000)), Bounds);
		}
		for (int32 i = 0; i < 2; i++) // ...which one after the other aren't loaded: what the editor has of them is what was saved
		{
			for (TObjectPtr<UNavigationDataChunk>& Chunk : Cells[i]->GetMutableNavDataChunk())
			{
				UNavigationDataChunk* Kept = DuplicateObject<UNavigationDataChunk>(Chunk, Cells[i]);
				for (const FName& Agent : Agents)
				{
					if (ARecastNavMesh* Nav = Of(Level, Agent); Chunk->NavigationDataName == Nav->GetFName())
					{
						Nav->DetachNavMeshDataChunk(*CastChecked<URecastNavMeshDataChunk>(Chunk));
					}
				}
				Chunk = Kept;
			}
			Check(FPurrBuild::Build(Level) && Baked() == Whole, i ? TEXT("and with none of them loaded") : TEXT("ground is in the match whole with a World Partition's cell that isn't loaded"));
		}
		int32 Left = 0;
		for (const FName& Agent : Agents)
		{
			TArray<FNavTileRef> All;
			const ARecastNavMesh* Nav = Of(Level, Agent);
			Nav->GetAllNavMeshTiles(All); // Those it has room for
			Left += All.FilterByPredicate([Nav](const FNavTileRef& One) { int32 X, Y, Layer; return Nav->GetNavMeshTileXY(One, X, Y, Layer); }).Num();
		}
		Check(!Left, *FString::Printf(TEXT("where the level's own NavMesh has nothing, before and after: %d tiles"), Left));
		Level->DestroyWorld(false);
	}

	// No ground, or none of an agent's
	void Missing(UWorld* World)
	{
		const TCHAR* const Spawned = TEXT("Chaser has a Purr Path Following that walks a baked NavMesh, and the match has none");
		auto Build = [World, Spawned](const bool bBuilds, const TCHAR* What)
		{
			FListens Listens;
			const bool bBuilt = FPurrBuild::Build(World);
			Check(bBuilt == bBuilds && Listens.Said.Contains(Spawned) != bBuilds, *FString::Printf(TEXT("%s: %s"), What, *Listens.Said.Left(400).Replace(TEXT("\n"), TEXT(" "))));
		};
		Build(true, TEXT("a level with nobody who walks needs no ground, whatever the project's C++ asks and spawns"));
		ANest* Nest = World->SpawnActor<ANest>();
		Build(true, TEXT("nor one with a spawner that's given no class"));
		Nest->Kind = AChaser::StaticClass();
		Build(false, TEXT("one with a spawner of walkers doesn't build"));
		Nest->Destroy();
		ABurrow* Burrow = World->SpawnActor<ABurrow>();
		Build(false, TEXT("nor one with a spawner that names their class in its C++"));
		Burrow->Destroy();
		AScout* Scout = World->SpawnActor<AScout>();
		FString Said;
		{
			FListens Listens;
			Check(!FPurrBuild::Build(World), TEXT("one with a walker and no ground doesn't build"));
			Said = Listens.Said;
		}
		Check(Said.Contains(TEXT("Scout.cpp:19:")) && Said.Contains(TEXT("PUE0088")) && Said.Contains(TEXT("Add a Nav Mesh Bounds Volume")), *FString::Printf(TEXT("and it's said where it asks, with what to do: %s"), *Said.Left(300).Replace(TEXT("\n"), TEXT(" "))));
		Scout->Destroy();
		Lost(World, NAME_None, TEXT("Guard has a Purr Path Following that walks a baked NavMesh, and the match has none. Add a Nav Mesh Bounds Volume"));
	}
}

void CheckNavigation(UPurrMatch* Match, UWorld* World)
{
	Missing(World);
	// A game's world makes no ground of its own unless it's to change while it plays
	FNumericProperty* Makes = CastFieldChecked<FEnumProperty>(ARecastNavMesh::StaticClass()->FindPropertyByName(TEXT("RuntimeGeneration")))->GetUnderlyingProperty();
	void* Its = ARecastNavMesh::StaticClass()->FindPropertyByName(TEXT("RuntimeGeneration"))->ContainerPtrToValuePtr<void>(GetMutableDefault<ARecastNavMesh>());
	const int64 Was = Makes->GetSignedIntPropertyValue(Its);
	Makes->SetIntPropertyValue(Its, int64(ERuntimeGenerationType::Dynamic));
	const TSet<AActor*> Before([&] { TSet<AActor*> Has; for (TActorIterator<AActor> One(World); One; ++One) Has.Add(*One); return Has; }());
	for (const bool bPieces : { false, true })
	{
		bPieces ? Garden(World) : Yard(World);
		UNavigationSystemV1* System = Paths(World, FNavigationSystemRunMode::GameMode);
		const bool bLaid = HasGround(World, System, Agents[0]) && HasGround(World, System, Agents[1]);
		Check(bLaid, TEXT("Unreal makes the ground of the project's two agents"));
		if (bLaid && bPieces)
		{
			Pieces(Match, World, System);
		}
		else if (bLaid)
		{
			Survey(Match, World, System);
			Walk(Match, World);
			Follow(Match, World);
		}
		if (System)
		{
			System->CleanUp(FNavigationSystem::ECleanupMode::CleanupWithWorld);
			World->SetNavigationSystem(nullptr);
		}
		for (TActorIterator<AActor> One(World); One; ++One)
		{
			if (!Before.Contains(*One))
			{
				One->Destroy();
			}
		}
	}
	Makes->SetIntPropertyValue(Its, Was);
	Saved();
}
