#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Shapes.generated.h"

// What several games have: bodies with no code of their own, a shape and what a scene sets of it
UCLASS()
class ABall : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ABall()
	{
		Shape = CreateDefaultSubobject<USphereComponent>(TEXT("Shape"));
		Shape->InitSphereRadius(50);
		Shape->SetCollisionProfileName(TEXT("PhysicsActor"));
		SetRootComponent(Shape);
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
		Body->Mass = 1;
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Shape;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
};

UCLASS()
class ACrate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ACrate()
	{
		Shape = CreateDefaultSubobject<UBoxComponent>(TEXT("Shape"));
		Shape->InitBoxExtent(FVector(50, 50, 50));
		Shape->SetCollisionProfileName(TEXT("PhysicsActor"));
		SetRootComponent(Shape);
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
		Body->Mass = 10;
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Shape;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
};

UCLASS()
class APill : public ASimulatedActor
{
	GENERATED_BODY()
public:
	APill()
	{
		Shape = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Shape"));
		Shape->InitCapsuleSize(30, 80);
		Shape->SetCollisionProfileName(TEXT("PhysicsActor"));
		SetRootComponent(Shape);
		Body = CreateDefaultSubobject<UPurrBodyComponent>(TEXT("Body"));
		Body->Mass = 5;
	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCapsuleComponent> Shape;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
};
