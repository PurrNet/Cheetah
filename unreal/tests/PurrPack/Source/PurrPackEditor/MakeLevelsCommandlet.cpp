#include "MakeLevelsCommandlet.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Guard.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "LevelInstance/LevelInstanceActor.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "Packed.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, PurrPackEditor);

namespace
{
	const TCHAR* const Path = TEXT("/Game/");

	UWorld* Made(const TCHAR* Name, bool bPartition)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, Name, CreatePackage(*(FString(Path) + Name)), true, ERHIFeatureLevel::Num,
			&UWorld::InitializationValues().CreateWorldPartition(bPartition).EnableWorldPartitionStreaming(bPartition));
		World->SetFlags(RF_Public | RF_Standalone);
		AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator::ZeroRotator);
		Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Floor->SetActorScale3D(FVector(20, 20, 1));
		return World;
	}

	bool Saved(UObject* Asset, const FString& End)
	{
		UPackage* Package = Asset->GetPackage();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		bool bSaved = UPackage::SavePackage(Package, Asset, *FPackageName::LongPackageNameToFilename(Package->GetName(), End), Args);
		Args.TopLevelFlags = RF_Standalone;
		for (UPackage* Actor : Package->GetExternalPackages())
		{
			bSaved &= UPackage::SavePackage(Actor, nullptr, *FPackageName::LongPackageNameToFilename(Actor->GetName(), FPackageName::GetAssetPackageExtension()), Args);
		}
		return bSaved;
	}
}

int32 UMakeLevelsCommandlet::Main(const FString&)
{
	// A room for Level Instances, with a crate of its own that falls on its floor
	UWorld* Room = Made(TEXT("Room"), false);
	Room->SpawnActor<APacked>(FVector(0, 0, 300), FRotator::ZeroRotator);
	Room->PersistentLevel->ConvertAllActorsToPackaging(true);
	if (!Saved(Room, FPackageName::GetMapPackageExtension())) return 1;
	Room->CleanupWorld();
	int32 Number = 0;
	for (const TCHAR* Name : { TEXT("First"), TEXT("Second"), TEXT("Third") })
	{
		Number++;
		UWorld* World = Made(Name, Number == 2);
		if (Number < 3)
		{
			APacked* Crate = World->SpawnActor<APacked>(FVector(0, 0, 300), FRotator::ZeroRotator);
			Crate->Number = Number;
			Crate->Tags = { TEXT("Placed") };
			if (Number == 2) Crate->Drops = APacked::StaticClass();
		}
		if (Number == 2)
		{
			ALevelInstance* Beside = World->SpawnActor<ALevelInstance>(FVector(3000, 0, 0), FRotator::ZeroRotator);
			Beside->SetWorldAsset(TSoftObjectPtr<UWorld>(FSoftObjectPath(TEXT("/Game/Room.Room"))));
		}
		const bool bSaved = Saved(World, FPackageName::GetMapPackageExtension());
		World->CleanupWorld();
		if (!bSaved) return 1;
	}
	// The project's authenticator, which nothing but its settings names
	UPackage* Package = CreatePackage(TEXT("/Game/BP_Guard"));
	UBlueprint* Guard = FKismetEditorUtilities::CreateBlueprint(UPackedGuard::StaticClass(), Package, TEXT("BP_Guard"), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
	Guard->GeneratedClass->GetDefaultObject<UPackedGuard>()->Word = TEXT("sesame");
	return Saved(Guard, FPackageName::GetAssetPackageExtension()) ? 0 : 1;
}
