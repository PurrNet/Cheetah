#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Garage.generated.h"

UCLASS()
class ACar : public ASimulatedActor
{
	GENERATED_BODY()
};

UCLASS()
class APerson : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FString Called;
};

// Who is on a car as it's destroyed stays, whenever they got on, and who got off to another in that tick is on that one
UCLASS()
class AGarage : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<ACar> Car;
	UPROPERTY() TObjectPtr<ACar> Van;
	UPROPERTY() TObjectPtr<APerson> Early;
	UPROPERTY() TObjectPtr<APerson> Driver;
	UPROPERTY() TObjectPtr<APerson> Passenger;
	UPROPERTY() TObjectPtr<APerson> Late;
	UPROPERTY() TObjectPtr<APerson> Dog;
	UPROPERTY() int32 Step = 0;

	APerson* Made(const TCHAR* Name, float X)
	{
		APerson* One = Match::Spawn<APerson>(FVector(X, 0, 0), FRotator::ZeroRotator);
		One->Called = Name;
		return One;
	}

	void Say(const APerson* Who) const
	{
		if (!IsValid(Who)) UE_LOG(LogTemp, Display, TEXT("gone"));
		else UE_LOG(LogTemp, Display, TEXT("%s: at %.0f, on %s"), *Who->Called, Who->GetActorLocation().X, Who->GetAttachParentActor() == nullptr ? TEXT("nothing") : Who->GetAttachParentActor() == Van ? TEXT("the van") : TEXT("another"));
	}

	SIMULATE() void Work()
	{
		Step++;
		if (Step == 1)
		{
			Car = Match::Spawn<ACar>(FVector(100, 0, 0), FRotator::ZeroRotator);
			Van = Match::Spawn<ACar>(FVector(500, 0, 0), FRotator::ZeroRotator);
			Early = Made(TEXT("early"), 1);
			Driver = Made(TEXT("driver"), 2);
			Passenger = Made(TEXT("passenger"), 3);
			Late = Made(TEXT("late"), 4);
			Dog = Made(TEXT("dog"), 5);
		}
		if (Step == 2)
		{
			Early->AttachToActor(Car, FAttachmentTransformRules::KeepWorldTransform);
			Passenger->AttachToActor(Car, FAttachmentTransformRules::KeepWorldTransform);
			Dog->AttachToActor(Passenger, FAttachmentTransformRules::KeepWorldTransform);
		}
		if (Step == 4)
		{
			Driver->AttachToActor(Car, FAttachmentTransformRules::KeepWorldTransform);
			Passenger->AttachToActor(Van, FAttachmentTransformRules::KeepWorldTransform);
			Car->Destroy();
			Late->AttachToActor(Car, FAttachmentTransformRules::KeepWorldTransform); // It's gone: nothing
		}
		if (Step == 5)
		{
			UE_LOG(LogTemp, Display, TEXT("the car is gone: %s"), IsValid(Car) ? TEXT("no") : TEXT("yes"));
			Say(Early);
			Say(Driver);
			Say(Passenger);
			Say(Late);
			Say(Dog);
		}
	}
};
