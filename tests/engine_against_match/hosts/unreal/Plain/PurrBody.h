#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Simulated.h"
#include "PurrBody.generated.h"

UENUM(BlueprintType)
enum class EPurrBodyType : uint8 { Dynamic, Kinematic };

UENUM(BlueprintType)
enum class EPurrPlane : uint8 { Project, None, YZPlane, XZPlane, XYPlane };

/**
 * Simulate Physics of its Actor's root and that root's own settings, set as the Actor comes to be. Its calls are the root's
 * own of the same names.
 */
UCLASS(ClassGroup = (Plain), meta = (BlueprintSpawnableComponent))
class UPurrBodyComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPurrBodyComponent() { bWantsInitializeComponent = true; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") EPurrBodyType Type = EPurrBodyType::Dynamic;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") float Mass = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") FVector CenterOfMassOffset = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") float GravityScale = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") float LinearDamping = 0.01f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") float AngularDamping = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") bool bOverrideMaxAngularVelocity = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") float MaxAngularVelocity = 3600;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") bool bUseCCD = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Body") bool bStartAwake = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constraints") EPurrPlane Plane = EPurrPlane::Project;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constraints") bool bLockXTranslation = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constraints") bool bLockYTranslation = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constraints") bool bLockZTranslation = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constraints") bool bLockXRotation = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constraints") bool bLockYRotation = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Constraints") bool bLockZRotation = false;

	virtual void InitializeComponent() override;
	/** The root, or the first component with collision where that has none. */
	UPrimitiveComponent* Is() const;

	UFUNCTION(BlueprintPure, Category = "Body") FVector GetPhysicsLinearVelocity() const { return Is()->GetPhysicsLinearVelocity(); }
	UFUNCTION(BlueprintPure, Category = "Body") FVector GetPhysicsAngularVelocityInRadians() const { return Is()->GetPhysicsAngularVelocityInRadians(); }
	UFUNCTION(BlueprintPure, Category = "Body") FVector GetPhysicsAngularVelocityInDegrees() const { return Is()->GetPhysicsAngularVelocityInDegrees(); }
	UFUNCTION(BlueprintPure, Category = "Body") float GetMass() const { return Is()->GetMass(); }
	UFUNCTION(BlueprintPure, Category = "Body") float GetLinearDamping() const { return Is()->GetLinearDamping(); }
	UFUNCTION(BlueprintPure, Category = "Body") float GetAngularDamping() const { return Is()->GetAngularDamping(); }
	UFUNCTION(BlueprintPure, Category = "Body") float GetMaxAngularVelocityInRadians() const { return Is()->BodyInstance.GetMaxAngularVelocityInRadians(); }
	UFUNCTION(BlueprintPure, Category = "Body") bool IsGravityEnabled() const { return Is()->IsGravityEnabled(); }
	UFUNCTION(BlueprintPure, Category = "Body") bool IsSimulatingPhysics() const { return Is()->IsSimulatingPhysics(); }
	UFUNCTION(BlueprintPure, Category = "Body") bool IsAnyRigidBodyAwake() const { return Is()->IsAnyRigidBodyAwake(); }
	UFUNCTION(BlueprintPure, Category = "Body") FVector GetPhysicsLinearVelocityAtPoint(FVector Point) const { return Is()->GetPhysicsLinearVelocityAtPoint(Point); }
	UFUNCTION(BlueprintPure, Category = "Body") FVector GetCenterOfMass() const { return Is()->GetCenterOfMass(); }

	UFUNCTION(BlueprintCallable, Category = "Body") void SetPhysicsLinearVelocity(FVector NewVelocity, bool bAddToCurrent = false) { Is()->SetPhysicsLinearVelocity(NewVelocity, bAddToCurrent); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetPhysicsAngularVelocityInRadians(FVector NewVelocity, bool bAddToCurrent = false) { Is()->SetPhysicsAngularVelocityInRadians(NewVelocity, bAddToCurrent); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetPhysicsAngularVelocityInDegrees(FVector NewVelocity, bool bAddToCurrent = false) { Is()->SetPhysicsAngularVelocityInDegrees(NewVelocity, bAddToCurrent); }
	UFUNCTION(BlueprintCallable, Category = "Body") void AddImpulse(FVector Impulse, bool bVelChange = false) { Is()->AddImpulse(Impulse, NAME_None, bVelChange); }
	UFUNCTION(BlueprintCallable, Category = "Body") void AddAngularImpulseInRadians(FVector Impulse, bool bVelChange = false) { Is()->AddAngularImpulseInRadians(Impulse, NAME_None, bVelChange); }
	UFUNCTION(BlueprintCallable, Category = "Body") void AddAngularImpulseInDegrees(FVector Impulse, bool bVelChange = false) { Is()->AddAngularImpulseInDegrees(Impulse, NAME_None, bVelChange); }
	UFUNCTION(BlueprintCallable, Category = "Body") void AddForce(FVector Force, bool bAccelChange = false) { Is()->AddForce(Force, NAME_None, bAccelChange); }
	UFUNCTION(BlueprintCallable, Category = "Body") void AddTorqueInRadians(FVector Torque, bool bAccelChange = false) { Is()->AddTorqueInRadians(Torque, NAME_None, bAccelChange); }
	UFUNCTION(BlueprintCallable, Category = "Body") void AddTorqueInDegrees(FVector Torque, bool bAccelChange = false) { Is()->AddTorqueInDegrees(Torque, NAME_None, bAccelChange); }
	UFUNCTION(BlueprintCallable, Category = "Body") void AddForceAtLocation(FVector Force, FVector Location) { Is()->AddForceAtLocation(Force, Location); }
	UFUNCTION(BlueprintCallable, Category = "Body") void AddImpulseAtLocation(FVector Impulse, FVector Location) { Is()->AddImpulseAtLocation(Impulse, Location); }
	UFUNCTION(BlueprintCallable, Category = "Body") void AddRadialForce(FVector Origin, float Radius, float Strength, ERadialImpulseFalloff Falloff, bool bAccelChange = false) { Is()->AddRadialForce(Origin, Radius, Strength, Falloff, bAccelChange); }
	UFUNCTION(BlueprintCallable, Category = "Body") void AddRadialImpulse(FVector Origin, float Radius, float Strength, ERadialImpulseFalloff Falloff, bool bVelChange = false) { Is()->AddRadialImpulse(Origin, Radius, Strength, Falloff, bVelChange); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetCenterOfMass(FVector Offset) { Is()->SetCenterOfMass(Offset); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetMassOverrideInKg(float MassInKg, bool bOverrideMass = true) { Is()->SetMassOverrideInKg(NAME_None, MassInKg, bOverrideMass); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetUseCCD(bool bInUseCCD) { Is()->SetUseCCD(bInUseCCD); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetEnableGravity(bool bGravityEnabled) { Is()->SetEnableGravity(bGravityEnabled); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetSimulatePhysics(bool bSimulate) { Is()->SetSimulatePhysics(bSimulate); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetLinearDamping(float InDamping) { Is()->SetLinearDamping(InDamping); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetAngularDamping(float InDamping) { Is()->SetAngularDamping(InDamping); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetPhysicsMaxAngularVelocityInDegrees(float NewMaxAngVel, bool bAddToCurrent = false) { Is()->SetPhysicsMaxAngularVelocityInDegrees(NewMaxAngVel, bAddToCurrent); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetPhysicsMaxAngularVelocityInRadians(float NewMaxAngVel, bool bAddToCurrent = false) { Is()->SetPhysicsMaxAngularVelocityInRadians(NewMaxAngVel, bAddToCurrent); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetCollisionResponseToChannel(ECollisionChannel Channel, ECollisionResponse NewResponse) { Is()->SetCollisionResponseToChannel(Channel, NewResponse); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetCollisionResponseToAllChannels(ECollisionResponse NewResponse) { Is()->SetCollisionResponseToAllChannels(NewResponse); }
	UFUNCTION(BlueprintCallable, Category = "Body") void SetCollisionObjectType(ECollisionChannel Channel) { Is()->SetCollisionObjectType(Channel); }
	UFUNCTION(BlueprintCallable, Category = "Body") void WakeAllRigidBodies() { Is()->WakeAllRigidBodies(); }
	UFUNCTION(BlueprintCallable, Category = "Body") void PutAllRigidBodiesToSleep() { Is()->PutAllRigidBodiesToSleep(); }
};
