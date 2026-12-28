#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class ALampPost : public AActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Lit = 0;
	void Light();
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<ALampPost> Lamp;
	UPROPERTY(EditAnywhere) TObjectPtr<AActor> Any;
	UPROPERTY() int32 Sum = 0;

	virtual void Tick(float Delta) override { Any->SetActorLocation(FVector::ZeroVector); }
	SIMULATE() void Work()
	{
		Sum += Lamp->Lit;
		Sum += Any->Lit;
		Lamp->Light();
		if (Cast<ALampPost>(Any)) Sum++;
	}
};
