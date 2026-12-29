#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/GameViewportClient.h"
#include "Misc/EngineVersionComparison.h"
#include "Slate/SceneViewport.h"
#include "PurrCamerasTest.generated.h"

/** A game's viewport with its pointer where the test puts it. */
UCLASS(Transient)
class UPointedViewport : public UGameViewportClient
{
	GENERATED_BODY()

public:
	FVector2D Pointer = FVector2D(-1, -1); // Off the game

	virtual bool GetMousePosition(FVector2D& At) const override
	{
		At = Pointer;
		return Pointer.X >= 0;
	}
};

/** A camera that sees what the test says. */
UCLASS(Transient, NotPlaceable)
class APointedCamera : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	void See(const FMinimalViewInfo& View)
	{
		SetCameraCachePOV(View);
		SetCameraCacheTime(1);
	}
};

/** A player of this machine's with a screen and a camera, and no window: Unreal's own answers about both are what the match's are held to. */
struct FScreen
{
	struct FStandIn : FSceneViewport
	{
		explicit FStandIn(FIntPoint Pixels) :
#if UE_VERSION_OLDER_THAN(5, 8, 0)
			FSceneViewport(nullptr, TSharedPtr<SViewport>())
#else
			FSceneViewport(TSharedPtr<SViewport>())
#endif
		{
			SizeX = Pixels.X;
			SizeY = Pixels.Y;
		}
	};

	FStandIn Size;
	class UGameInstance* Game;
	UPointedViewport* Viewport;
	class ULocalPlayer* Local;
	class APlayerController* Player;
	APointedCamera* Camera;
	FString Emulated;

	FScreen(class UGameInstance* InGame, class UWorld* World, FIntPoint Pixels);
	~FScreen();
	void See(const FMinimalViewInfo& View) const { Camera->See(View); }
};
