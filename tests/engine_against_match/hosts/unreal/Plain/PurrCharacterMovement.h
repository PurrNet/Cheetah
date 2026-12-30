#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Simulated.h"
#include "PurrCharacterMovement.generated.h"

USTRUCT(BlueprintType)
struct FLanded : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() float Speed = 0;
};

#ifdef __clang__ // Those by the names of Unreal's own hide them
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Woverloaded-virtual"
#endif
/** Unreal's own Character Movement, with those of its settings that a Character or a setter of its has in the names the match's component has them by. */
UCLASS(Blueprintable, ClassGroup = (Plain), meta = (BlueprintSpawnableComponent))
class UPurrCharacterMovement : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UPurrCharacterMovement()
	{
		bRunPhysicsWithNoController = true; // Nobody plays it
		NavAgentProps.bCanCrouch = true;
	}

	// Hidden, where Unreal's own is another type or not for all
	float WalkableFloorAngle = 44.765f;
	float CrouchedHalfHeight = 40;
	float RotationRate = 360;
	int32 JumpMaxCount = 1;
	float JumpMaxHoldTime = 0;

	virtual void InitializeComponent() override
	{
		Super::InitializeComponent();
		SetWalkableFloorAngle(WalkableFloorAngle);
		SetCrouchedHalfHeight(CrouchedHalfHeight);
		Super::RotationRate = FRotator(0, RotationRate, 0);
		CharacterOwner->JumpMaxCount = JumpMaxCount;
		CharacterOwner->JumpMaxHoldTime = JumpMaxHoldTime;

	}

	UFUNCTION(BlueprintCallable, Category = "Plain")
	void AddMovementInput(FVector Direction, float Scale = 1) { CharacterOwner->AddMovementInput(Direction, Scale); }
	/** Held for as long as it's said each tick. */
	UFUNCTION(BlueprintCallable, Category = "Plain")
	void Jump()
	{
		CharacterOwner->Jump();
		bSaid = true;
	}
	void Crouch() { CharacterOwner->Crouch(); }
	void UnCrouch() { CharacterOwner->UnCrouch(); }
	UFUNCTION(BlueprintCallable, Category = "Plain")
	void Launch(FVector Speed, bool bXYOverride = false, bool bZOverride = false) { CharacterOwner->LaunchCharacter(Speed, bXYOverride, bZOverride); }
	UFUNCTION(BlueprintCallable, Category = "Plain")
	void StopMovement() { StopMovementImmediately(); }

	virtual void TickComponent(float Seconds, ELevelTick Kind, FActorComponentTickFunction* By) override
	{
		if (!bSaid) CharacterOwner->StopJumping();
		bSaid = false;
		Super::TickComponent(Seconds, Kind, By);
	}

private:
	bool bSaid = false;
};
#ifdef __clang__
#pragma clang diagnostic pop
#endif
