#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

USTRUCT()
struct FSecretTold : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Which = 0;
	UPROPERTY() TArray<FAudience> Seers;
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FPlayerCamera Kept;
	UPROPERTY() FHitResult Met;

	SIMULATE(WithOwner) void Aim()
	{
		FVector From;
		FRotator Way;
		FHitResult Hit;
		if (Input::DeprojectMousePositionToWorld(From, Way)) Met = Hit;
		if (Input::DeprojectMousePositionToWorld(From)) Met = Hit;
		if (Input::GetHitResultUnderCursor(ECC_Visibility, true, Hit)) Met = Hit;
		if (Input::GetHitResultUnderCursor(Channel, false, Hit)) Met = Hit;
		if (Input::GetHitResultUnderCursor(ECC_Visibility, false, Met)) return;
		const float Wide = FPlayerCamera::Of(OwnerId).FieldOfView;
		const FPlayerCamera Cam = FPlayerCamera::Get(OwnerId);
		Cam.Zoom();
		const FVector Eye = Input::GetCameraLocation();
		for (int32 Finger = 0; Finger < 2; Finger++) if (Input::IsKeyDown(EKeys::TouchKeys[Finger])) return;
		float X = 0;
		Input::GetInputTouchState(ETouchIndex::Touch11, X, X, bOut);
	}

	COMMAND(WithOwnership) void Look(const FPlayerCamera& From) {}
	ON(SecretTold, Local) UFUNCTION() void Hear(const FSecretTold& Event);
};
