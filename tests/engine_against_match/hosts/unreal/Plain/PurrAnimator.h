#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Components/ActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Simulated.h"
#include "PurrAnimator.generated.h"

/**
 * The Animation Blueprint of its Actor's mesh, which Unreal plays: a variable is set on the Anim Instance, as a game does from
 * C++, and a bone is asked of the mesh. What a graph's layers and states are asked for has no one counterpart, and isn't here.
 */
UCLASS(ClassGroup = (Plain), meta = (BlueprintSpawnableComponent))
class UPurrAnimatorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPurrAnimatorComponent();

	UFUNCTION(BlueprintPure, Category = "Animator") float GetFloat(FName Parameter) const;
	UFUNCTION(BlueprintPure, Category = "Animator") int32 GetInteger(FName Parameter) const { return int32(GetFloat(Parameter)); }
	UFUNCTION(BlueprintPure, Category = "Animator") bool GetBool(FName Parameter) const { return GetFloat(Parameter) != 0; }
	UFUNCTION(BlueprintCallable, Category = "Animator") void SetFloat(FName Parameter, float Value);
	UFUNCTION(BlueprintCallable, Category = "Animator") void SetInteger(FName Parameter, int32 Value);
	UFUNCTION(BlueprintCallable, Category = "Animator") void SetBool(FName Parameter, bool bValue) { SetInteger(Parameter, bValue); }

	/** Of its first state machine. */
	UFUNCTION(BlueprintPure, Category = "Animator") FString GetCurrentStateName(int32 Layer = 0) const;
	UFUNCTION(BlueprintPure, Category = "Animator") float GetPlayRate() const { return Mesh()->GlobalAnimRateScale; }
	UFUNCTION(BlueprintCallable, Category = "Animator") void SetPlayRate(float Rate) { Mesh()->GlobalAnimRateScale = Rate; }

	UFUNCTION(BlueprintPure, Category = "Animator") FTransform GetSocketTransform(FName Socket) const { return Mesh()->GetSocketTransform(Socket); }
	UFUNCTION(BlueprintPure, Category = "Animator") FVector GetSocketLocation(FName Socket) const { return Mesh()->GetSocketLocation(Socket); }
	UFUNCTION(BlueprintPure, Category = "Animator") FRotator GetSocketRotation(FName Socket) const { return Mesh()->GetSocketRotation(Socket); }
	UFUNCTION(BlueprintPure, Category = "Animator") FQuat GetSocketQuaternion(FName Socket) const { return Mesh()->GetSocketQuaternion(Socket); }

	virtual void InitializeComponent() override;
	virtual void BeginPlay() override;
	/** Hands the Actor what its animations' notifies said this frame. */
	virtual void TickComponent(float Seconds, ELevelTick Kind, FActorComponentTickFunction* By) override;

private:
	USkeletalMeshComponent* Mesh() const;
	template <typename T>
	void Set(FName Parameter, T Value);
};
