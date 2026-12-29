#include "PurrCamerasTest.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedPlayerInput.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericApplication.h"
#include "Misc/EngineVersionComparison.h"
#include "Settings/LevelEditorPlaySettings.h"

FScreen::FScreen(UGameInstance* InGame, UWorld* World, FIntPoint Pixels) : Size(Pixels), Game(InGame)
{
	// Else the editor's build of Unreal asks Slate for a previewed device's shape, and a commandlet has no Slate
	ULevelEditorPlaySettings* Play = GetMutableDefault<ULevelEditorPlaySettings>();
	Emulated = Play->DeviceToEmulate;
	Play->DeviceToEmulate = TEXT("PurrTest");
#if UE_VERSION_OLDER_THAN(5, 8, 0)
	FSlateApplication::Create(MakeShared<GenericApplication>(nullptr)); // A viewport is made with a Slate there: this one has no windows
	Viewport = NewObject<UPointedViewport>(GEngine);
	FSlateApplication::Shutdown();
#else
	Viewport = NewObject<UPointedViewport>(GEngine);
#endif
	Viewport->AddToRoot();
	Viewport->Viewport = &Size;
	Game->GetWorldContext()->GameViewport = Viewport;
	Local = NewObject<ULocalPlayer>(GEngine);
	Local->AddToRoot();
	Local->ViewportClient = Viewport;
	Player = World->SpawnActor<APlayerController>();
	Local->Origin = FVector2D::ZeroVector;
	Local->Size = FVector2D(1, 1); // The whole of the viewport is this player's
	Player->Player = Local;
	Local->PlayerController = Player;
	Player->PlayerInput = NewObject<UEnhancedPlayerInput>(Player);
	if (Player->PlayerCameraManager)
	{
		Player->PlayerCameraManager->Destroy();
	}
	Player->PlayerCameraManagerClass = APointedCamera::StaticClass();
	Player->SpawnPlayerCameraManager();
	Camera = CastChecked<APointedCamera>(Player->PlayerCameraManager);
}

FScreen::~FScreen()
{
	Game->GetWorldContext()->GameViewport = nullptr;
	Viewport->Viewport = nullptr;
	Viewport->RemoveFromRoot();
	Local->PlayerController = nullptr;
	Local->RemoveFromRoot();
	Player->Player = nullptr;
	Player->Destroy();
	GetMutableDefault<ULevelEditorPlaySettings>()->DeviceToEmulate = Emulated;
}
