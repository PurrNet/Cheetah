#include "MakeFirstLevelCommandlet.h"

#include "Camera/CameraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "Mover.h"
#include "Spawner.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, FirstGameEditor);

static bool Saved(UObject* Asset, const FString& End)
{
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	return UPackage::SavePackage(Asset->GetPackage(), Asset, *FPackageName::LongPackageNameToFilename(Asset->GetPackage()->GetName(), End), Args);
}

int32 UMakeFirstLevelCommandlet::Main(const FString&)
{
	// The player: a Blueprint Class of Mover, with a Cube
	UBlueprint* Player = FKismetEditorUtilities::CreateBlueprint(AMover::StaticClass(), CreatePackage(TEXT("/Game/BP_Mover")), TEXT("BP_Mover"),
		BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
	USCS_Node* Cube = Player->SimpleConstructionScript->CreateNode(UStaticMeshComponent::StaticClass(), TEXT("Cube"));
	CastChecked<UStaticMeshComponent>(Cube->ComponentTemplate)->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Player->SimpleConstructionScript->AddNode(Cube);
	FKismetEditorUtilities::CompileBlueprint(Player);
	if (!Saved(Player, FPackageName::GetAssetPackageExtension())) return 1;

	// The level: the Spawner with its Player Class, and the camera
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("First"), CreatePackage(TEXT("/Game/First")));
	World->SetFlags(RF_Public | RF_Standalone);
	World->SpawnActor<ASpawner>()->PlayerClass = TSubclassOf<AMover>(Player->GeneratedClass.Get());
	ACameraActor* Camera = World->SpawnActor<ACameraActor>(FVector(-800, 0, 800), FRotator(-45, 0, 0));
	// Private, as it's for the Details panel
	FindFProperty<FByteProperty>(ACameraActor::StaticClass(), TEXT("AutoActivateForPlayer"))->SetPropertyValue_InContainer(Camera, uint8(EAutoReceiveInput::Player0));
	const bool bSaved = Saved(World, FPackageName::GetMapPackageExtension());
	World->CleanupWorld();
	return bSaved ? 0 : 1;
}

// Step 4, Play in the editor: FirstGamePlayers plays it, and says so in a file
DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FFirstPlayed, FAutomationTestBase*, Test, FString, Said, double, Until);
bool FFirstPlayed::Update()
{
	FString Words;
	FFileHelper::LoadFileToString(Words, *Said, FFileHelper::EHashOptions::None, FILEREAD_Silent);
	if (Words.Contains(TEXT("PASSED"))) return true;
	if (!Words.Contains(TEXT("FAILED")) && FPlatformTime::Seconds() < Until) return false;
	Test->AddError(FString::Printf(TEXT("Play didn't go as the page says: %s"), *Words));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFirstPlayTest, "FirstGame.Play", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FFirstPlayTest::RunTest(const FString&)
{
	FAutomationEditorCommonUtils::LoadMap(TEXT("/Game/First"));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FFirstPlayed(this, FPlatformMisc::GetEnvironmentVariable(TEXT("FIRST_GAME_SAID")), FPlatformTime::Seconds() + 900));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
