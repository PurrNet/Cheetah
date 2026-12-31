// Purr.Whole: a World Partition whose Actors nobody has loaded, and Level Instances, play whole: what's simulated in them is
// in the match, and stands on what's there

#include "PurrWholeTest.h"

#include "Algo/Count.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DataLayer/DataLayerEditorSubsystem.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "LevelInstance/LevelInstanceActor.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "PurrBodies.h"
#include "PurrBuild.h"
#include "PurrMatch.h"
#include "PurrTestCheck.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "WorldPartition/DataLayer/DataLayerAsset.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionActorDescInstance.h"
#include "WorldPartition/WorldPartitionHandle.h"
#include "WorldPartition/WorldPartitionHelpers.h"

AStander::AStander()
{
	UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
	Box->SetBoxExtent(FVector(50));
	Box->SetCollisionProfileName(TEXT("PhysicsActor"));
	RootComponent = Box;
	Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
}

namespace
{
	const TCHAR* const RoomLevel = TEXT("/Game/PurrWhole/Room");
	const TCHAR* const OpenLevel = TEXT("/Game/PurrWhole/Open");
	const TCHAR* const HouseLevel = TEXT("/Game/PurrWhole/House");

	AStaticMeshActor* Ground(UWorld* Level, const TCHAR* Label, FVector At, FVector Size)
	{
		AStaticMeshActor* Made = Level->SpawnActor<AStaticMeshActor>(At - FVector(0, 0, Size.Z / 2), FRotator::ZeroRotator);
		Made->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Made->SetActorScale3D(Size / 100);
		Made->SetActorLabel(Label);
		return Made;
	}

	AStander* Stander(UWorld* Level, int32 Which, FVector At)
	{
		AStander* Made = Level->SpawnActor<AStander>(At, FRotator::ZeroRotator);
		Made->Which = Which;
		Made->SetActorLabel(FString::Printf(TEXT("Stander%d"), Which));
		return Made;
	}

	// The room twice, one of them turned
	void Rooms(UWorld* Level)
	{
		for (const FTransform& At : { FTransform(FVector(-30000, 0, 1000)), FTransform(FRotator(0, 90, 0), FVector(-30000, 4000, 2000)) })
		{
			ALevelInstance* Made = Level->SpawnActor<ALevelInstance>(ALevelInstance::StaticClass(), At);
			Made->SetWorldAsset(TSoftObjectPtr<UWorld>(FSoftObjectPath(FString(RoomLevel) + TEXT(".Room"))));
		}
	}

	bool Save(UWorld* Level, const TCHAR* Name)
	{
		return UEditorLoadingAndSavingUtils::SaveMap(Level, Name);
	}

	UWorld* Edited()
	{
		return GEditor->GetEditorWorldContext().World();
	}

	int32 PiecesOf(UWorld* Level)
	{
		int32 Count = 0;
		for (TActorIterator<AStaticMeshActor> One(Level); One; ++One)
		{
			Count++;
		}
		return Count;
	}

	// The piece of ground of that name, loaded while what's returned is there
	FWorldPartitionReference PieceNamed(UWorld* Level, const TCHAR* Label)
	{
		UWorldPartition* Partition = Level->GetWorldPartition();
		FGuid Is;
		FWorldPartitionHelpers::ForEachActorDescInstance(Partition, [&](const FWorldPartitionActorDescInstance* One)
		{
			if (One->GetActorLabelString() == Label)
			{
				Is = One->GetGuid();
			}
			return !Is.IsValid();
		});
		return FWorldPartitionReference(Partition, Is);
	}

	struct FStanding
	{
		double Until = 0;
		TArray<TPair<int32, FVector>> Wanted; // Each stander, and where it comes to rest
		FString What;
		double First = 0;
	};

	// Whether the match of the level that plays has each stander where it's to be, shown by the level's own Actor. What
	// it asks is that the ground is there, so the height is to 5 cm: one that fell through isn't near it. Sideways it's to
	// 20 cm, as a box dropped flat slides while it lands: up to 12 cm, over falls of 10 cm to 3 m.
	bool Stands(FAutomationTestBase* Test, const TSharedRef<FStanding>& Its)
	{
		UWorld* World = GEditor->PlayWorld;
		UPurrMatch* Match = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UPurrMatch>() : nullptr;
		TArray<AStander*> Found;
		if (World) // Play may still be starting
		{
			for (TActorIterator<AStander> One(World); One; ++One)
			{
				Found.Add(*One);
			}
		}
		const bool bTicked = Match && Match->GetTick() >= 120 && Found.Num() && !Found.ContainsByPredicate([](const AStander* One) { return One->Stood < 100; });
		if (!bTicked && FPlatformTime::Seconds() < Its->Until)
		{
			return false;
		}
		FString Said;
		for (const AStander* One : Found)
		{
			Said += FString::Printf(TEXT(" %d at %s for %d ticks%s;"), One->Which, *One->GetActorLocation().ToCompactString(), One->Stood, One->IsNetStartupActor() ? TEXT("") : TEXT(", which the match spawned"));
		}
		bool bAll = Found.Num() == Its->Wanted.Num();
		for (const TPair<int32, FVector>& Want : Its->Wanted)
		{
			bAll &= Found.ContainsByPredicate([&](const AStander* One)
			{
				const FVector At = One->GetActorLocation();
				return One->Which == Want.Key && One->IsNetStartupActor() && FMath::Abs(At.Z - Want.Value.Z) < 5 && FVector::Dist2D(At, Want.Value) < 20;
			});
		}
		Test->TestTrue(FString::Printf(TEXT("%s:%s"), *Its->What, *Said), bAll);
		return true;
	}

	void Plays(FAutomationTestBase* Test, const FString& What, TArray<TPair<int32, FVector>> Wanted)
	{
		const TSharedRef<FStanding> Its = MakeShared<FStanding>();
		Its->What = What;
		Its->Wanted = MoveTemp(Wanted);
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Its]
		{
			Its->Until = FPlatformTime::Seconds() + 120;
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Test, Its] { return Stands(Test, Its); }));
		ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([] { return !GEditor->PlayWorld; }));
	}

	void Then(TFunction<void()> Do)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Do] { Do(); return true; }));
	}

	bool Opens(const TCHAR* Name)
	{
		return UEditorLoadingAndSavingUtils::LoadMap(FPackageName::LongPackageNameToFilename(Name, FPackageName::GetMapPackageExtension())) != nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPurrWholeTest, "Purr.Whole", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPurrWholeTest::RunTest(const FString&)
{
	TestAction(TEXT("IA_Lift"), EInputActionValueType::Axis1D); // Every match the project's own C++ makes reads it
	// Once a build: it's on a layer that begins unloaded
	AddExpectedMessage(TEXT("Stander9 isn't in the match: it's on a Data Layer"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1);

	UWorld* Room = GEditor->NewMap(false);
	Ground(Room, TEXT("Floor"), FVector::ZeroVector, FVector(1000, 1000, 100));
	Stander(Room, 2, FVector(200, 0, 150));
	Room->PersistentLevel->ConvertAllActorsToPackaging(true);
	TestTrue(TEXT("a level for Level Instances is saved"), Save(Room, RoomLevel));

	// How many pieces lie about, for what the build costs: -PurrPieces=3000
	int32 Pieces = 100;
	FParse::Value(FCommandLine::Get(), TEXT("-PurrPieces="), Pieces);
	UWorld* Open = GEditor->NewMap(true);
	if (!TestTrue(TEXT("a World Partition is made"), Open && Open->GetWorldPartition()))
	{
		return false;
	}
	Ground(Open, TEXT("FarGround"), FVector(50000, 0, 500), FVector(1000, 1000, 100));
	Stander(Open, 1, FVector(50000, 0, 700));
	for (int32 i = 0; i < Pieces; i++)
	{
		Ground(Open, TEXT("Piece"), FVector(-60000 + (i % 100) * 1200, 20000 + (i / 100) * 1200, 0), FVector(400, 400, 100));
	}
	Rooms(Open);
	{
		UDataLayerAsset* Later = NewObject<UDataLayerAsset>(CreatePackage(TEXT("/Game/PurrWhole/DL_Later")), TEXT("DL_Later"), RF_Public | RF_Standalone);
		Later->SetType(EDataLayerType::Runtime);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		TestTrue(TEXT("a Data Layer is saved"), UPackage::SavePackage(Later->GetPackage(), Later, *FPackageName::LongPackageNameToFilename(Later->GetPackage()->GetName(), FPackageName::GetAssetPackageExtension()), Args));
		FDataLayerCreationParameters Made;
		Made.DataLayerAsset = Later;
		UDataLayerEditorSubsystem* Layers = UDataLayerEditorSubsystem::Get();
		TestTrue(TEXT("an Actor is put on it"), Layers->AddActorToDataLayer(Stander(Open, 9, FVector(50200, 0, 700)), Layers->CreateDataLayerInstance(Made)));
	}
	TestTrue(TEXT("the World Partition is saved"), Save(Open, OpenLevel));

	UWorld* House = GEditor->NewMap(false);
	Rooms(House);
	TestTrue(TEXT("a level with nothing but Level Instances is saved"), Save(House, HouseLevel));

	const FVector Far(50000, 0, 550), One(-29800, 0, 1050), Two(-30000, 4200, 2050);
	Then([this, Pieces]
	{
		TestTrue(TEXT("the World Partition opens"), Opens(OpenLevel) && Edited()->GetWorldPartition());
		const int32 Loaded = PiecesOf(Edited());
		TestTrue(FString::Printf(TEXT("with none of its ground loaded: %d"), Loaded), Loaded == 0);
		double Took[2];
		for (double& Each : Took)
		{
			const double Began = FPlatformTime::Seconds();
			TestTrue(TEXT("a World Partition nobody has loaded builds"), FPurrBuild::Build(Edited()));
			Each = FPlatformTime::Seconds() - Began;
		}
		UE_LOG(LogTemp, Display, TEXT("PURR_TEST      a World Partition with %d pieces nobody loaded builds in %.1f s, and again in %.2f"), Pieces, Took[0], Took[1]);
		const int32 Left = Algo::CountIf(TActorRange<AStaticMeshActor>(Edited()), [](const AStaticMeshActor* One) { return One->GetLevel() == Edited()->PersistentLevel; });
		TestTrue(FString::Printf(TEXT("and leaves them unloaded: %d"), Left), Left == 0);
	});
	// The level of a Level Instance goes a frame or two after it, as the editor's own does
	const TSharedRef<double> Until = MakeShared<double>(0);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Until]
	{
		*Until = *Until ? *Until : FPlatformTime::Seconds() + 10;
		const int32 Left = PiecesOf(Edited());
		if (Left && FPlatformTime::Seconds() < *Until)
		{
			return false;
		}
		TestTrue(FString::Printf(TEXT("and those of its Level Instances: %d"), Left), Left == 0);
		return true;
	}));
	Plays(this, TEXT("what's simulated in a World Partition stands on ground nobody loaded, and in its Level Instances"), { { 1, Far }, { 2, One }, { 2, Two } });
	Then([this]
	{
		const FWorldPartitionReference Piece = PieceNamed(Edited(), TEXT("FarGround"));
		AActor* Raised = Piece.IsValid() ? Piece->GetActor() : nullptr;
		if (TestNotNull(TEXT("the ground is loaded, to be moved"), Raised))
		{
			TestTrue(TEXT("what was read of it is known"), FPurrBodies::Knows(Raised->GetExternalPackage()->GetFName()));
			Raised->SetActorLocation(Raised->GetActorLocation() - FVector(0, 0, 200));
			Raised->MarkPackageDirty();
			TestTrue(TEXT("and saved"), UEditorLoadingAndSavingUtils::SavePackages({ Raised->GetExternalPackage() }, false));
		}
	});
	Plays(this, TEXT("ground that was moved since is read again"), { { 1, Far - FVector(0, 0, 200) }, { 2, One }, { 2, Two } });
	Then([this] { TestTrue(TEXT("the level with nothing but Level Instances opens"), Opens(HouseLevel)); });
	Plays(this, TEXT("what's simulated in Level Instances of a level that has nothing else plays"), { { 2, One }, { 2, Two } });
	return true;
}
