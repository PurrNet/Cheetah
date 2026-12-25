#include "MakeArenaCommandlet.h"

#include "Arena.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Crate.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "Target.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, PurrArenaCheck);

int32 UMakeArenaCommandlet::Main(const FString&)
{
	const FString Path = TEXT("/Game/Arena");
	UPackage* Package = CreatePackage(*Path);
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Arena"), Package);
	World->SetFlags(RF_Public | RF_Standalone);

	const auto Block = [World](const TCHAR* Label, const FVector& At, const FVector& Size)
	{
		AStaticMeshActor* One = World->SpawnActor<AStaticMeshActor>(At, FRotator::ZeroRotator);
		One->SetActorLabel(Label);
		One->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		One->SetActorScale3D(Size / 100);
	};
	Block(TEXT("Ground"), FVector(0, 0, -110), FVector(20000, 20000, 100));
	Block(TEXT("Floor"), FVector(0, 0, -50), FVector(1800, 2600, 100));
	Block(TEXT("Wall Far"), FVector(850, 0, 50), FVector(100, 2600, 100));
	Block(TEXT("Wall Near"), FVector(-850, 0, 50), FVector(100, 2600, 100));
	Block(TEXT("Wall Left"), FVector(0, -1250, 50), FVector(1600, 100, 100));
	Block(TEXT("Wall Right"), FVector(0, 1250, 50), FVector(1600, 100, 100));

	World->SpawnActor<AArena>()->SetActorLabel(TEXT("Arena"));
	int32 Number = 0;
	for (const FVector& At : { FVector(0, -300, 51), FVector(0, 300, 51), FVector(200, 0, 51), FVector(200, 0, 152), FVector(-250, 120, 51), FVector(-250, -120, 51) })
	{
		World->SpawnActor<ACrate>(At, FRotator::ZeroRotator)->SetActorLabel(FString::Printf(TEXT("Crate %d"), ++Number));
	}
	Number = 0;
	for (const float Y : { -750.0f, 0.0f, 750.0f })
	{
		ATarget* Target = World->SpawnActor<ATarget>(FVector(650, Y, 100), FRotator::ZeroRotator);
		Target->SetActorLabel(FString::Printf(TEXT("Target %d"), ++Number));
		Target->Pace = 1 + 0.3f * Number;
	}

	ACameraActor* Camera = World->SpawnActor<ACameraActor>(FVector(-1350, 0, 1750), FRotator(-56, 0, 0));
	Camera->SetActorLabel(TEXT("Camera"));
	// Private, as it's for the Details panel
	FindFProperty<FByteProperty>(ACameraActor::StaticClass(), TEXT("AutoActivateForPlayer"))->SetPropertyValue_InContainer(Camera, uint8(EAutoReceiveInput::Player0));
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	Camera->GetCameraComponent()->SetFieldOfView(75);
	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0, 0, 1000), FRotator(-55, 35, 0));
	Sun->SetActorLabel(TEXT("Sun"));
	Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
	Sun->GetLightComponent()->SetIntensity(3);
	ASkyLight* Sky = World->SpawnActor<ASkyLight>(FVector(0, 0, 1000), FRotator::ZeroRotator);
	Sky->SetActorLabel(TEXT("Sky Light"));
	Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
	Sky->GetLightComponent()->SourceType = SLS_SpecifiedCubemap;
	Sky->GetLightComponent()->Cubemap = LoadObject<UTextureCube>(nullptr, TEXT("/Engine/EngineResources/GrayLightTextureCube.GrayLightTextureCube"));

	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bSaved = UPackage::SavePackage(Package, World, *FPackageName::LongPackageNameToFilename(Path, FPackageName::GetMapPackageExtension()), Args);
	World->CleanupWorld();
	return bSaved ? 0 : 1;
}
