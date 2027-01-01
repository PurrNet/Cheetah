// Kill Z: what physics or a character's movement takes under it is destroyed
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrCharacterMovement.h"
#include "Falls.generated.h"

UCLASS()
class ACrate : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Number = 0;

	ON(Destroyed) void Gone();
};

// Comes back up the first time, and only then falls out of the world
UCLASS()
class ABuoy : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Number = 0;
	UPROPERTY() int32 Fell = 0;

	ON(Spawned) void Sink();
	virtual void FellOutOfWorld(const class UDamageType& dmgType) override;
	ON(Destroyed) void Gone();
};

// ...and in its own way, as it's an ABuoy
UCLASS()
class ALamp : public ABuoy
{
	GENERATED_BODY()

public:
	virtual void FellOutOfWorld(const UDamageType& Type) override;
};

UCLASS()
class ADiver : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Number = 0;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;

	ON(Destroyed) void Gone();
};
